/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** phy-rcar-gen2.c: init / exit / power_on / power_off sequences against a
** model, after a real probe (both SoC data variants).
**
** The test plays the generic PHY core: ops->init only on a PHY that is not
** initialized, ->exit only on an initialized, powered-off one, ->power_on
** only on an initialized, powered-off one, ->power_off on a powered one.
**
** Model / invariants, checked after every op:
**   - the two PHYs of a channel are exclusive: init returns -EBUSY exactly
**     when the other PHY of the channel holds it, 0 otherwise;
**   - after a successful init, UGCTRL2's channel field holds that PHY's
**     select value and every other UGCTRL2 bit is unchanged;
**   - the USBHS clock is enabled once per held channel (balanced);
**   - power_on / power_off touch UGCTRL / LPSTS exactly as documented in
**     the driver (PLLRESET, CONNECT, SUSPM), and only for the PHYs they
**     apply to; power_on reports -ETIMEDOUT iff the PLL never locks;
**   - the driver spinlock is released after every op.
*/
#include "hegel_c.h"
#include "phy-rcar-gen2.c"

#define MAXPHY 6

static void test_ops (hegel_testcase * tc)
{
  bool rz = HEGEL_DRAW_BOOL ();
  const struct rcar_gen2_phy_data * data = rz ? &rz_g1c_usb_phy_data : &rcar_gen2_usb_phy_data;

  /* channels: rz -> {0}; rcar -> 0 and/or 2, in drawn order */
  u32 regs[2]; int nch;
  if (rz) { regs[0] = 0; nch = 1; }
  else {
    int pick = hegel_draw_int (tc, 0, 3);   /* 0:{0} 1:{2} 2:{0,2} 3:{2,0} */
    if (pick == 0) { regs[0] = 0; nch = 1; }
    else if (pick == 1) { regs[0] = 2; nch = 1; }
    else if (pick == 2) { regs[0] = 0; regs[1] = 2; nch = 2; }
    else { regs[0] = 2; regs[1] = 0; nch = 2; }
  }
  struct device_node * np = hegel_alloc (tc, sizeof *np);
  np->available = true;
  for (int i = 0; i < nch; i++) {
    struct device_node * c = hegel_alloc (tc, sizeof *c);
    c->available = true;
    sim_of_add_prop (c, "reg", true, regs[i]);
    np->children[np->nchildren++] = c;
  }

  sim_mmio_setup (0x100, 0);
  sim_set32 (USBHS_UGCTRL2, (u32) hegel_draw_u64 (tc, 0, UINT32_MAX));
  sim_set32 (USBHS_UGCTRL, (u32) hegel_draw_u64 (tc, 0, UINT32_MAX));
  sim_set16 (USBHS_LPSTS, (u16) hegel_draw_int (tc, 0, 0xffff));
  bool lock = HEGEL_DRAW_BOOL ();
  sim_set32 (USBHS_UGSTS, lock ? USBHS_UGSTS_LOCK : 0);

  static struct platform_device pdev;
  static struct clk usbhs;
  memset (&usbhs, 0, sizeof usbhs);
  sim_pdev_init (&pdev, np);
  pdev.dev.match_data = data;
  pdev.dev.clks[0].name = "usbhs";
  pdev.dev.clks[0].clk = &usbhs;
  pdev.dev.nclks = 1;
  int ret = rcar_gen2_phy_probe (&pdev);
  HEGEL_ASSERT (ret == 0, "probe failed (%d)", ret);
  struct rcar_gen2_phy_driver * drv = pdev.dev.drvdata;
  HEGEL_ASSERT (drv && drv->num_channels == nch, "bad channel count");

  int owner[2] = { -1, -1 };
  bool inited[MAXPHY] = { 0 }, powered[MAXPHY] = { 0 };
  int nops = hegel_draw_int (tc, 1, 30);
  char note[160];
  snprintf (note, sizeof note, "rz=%d nch=%d regs=%u,%u lock=%d", rz, nch, regs[0],
            nch > 1 ? regs[1] : 99, lock);
  hegel_note (tc, note);

  for (int k = 0; k < nops; k++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    int ci = hegel_draw_int (tc, 0, nch - 1);
    int pn = hegel_draw_int (tc, 0, 1);
    int op = hegel_draw_int (tc, 0, 3);
    hegel_stop_span (tc, 0);
    int p = ci * 2 + pn;
    struct rcar_gen2_channel * ch = &drv->channels[ci];
    struct rcar_gen2_phy * ph = &ch->phys[pn];
    struct phy * gp = ph->phy;
    u32 ug2_before = sim_reg32 (USBHS_UGCTRL2);
    u32 ug_before = sim_reg32 (USBHS_UGCTRL);
    u16 lp_before = sim_reg16 (USBHS_LPSTS);
    static const char * names[] = { "init", "exit", "power_on", "power_off" };
    snprintf (note, sizeof note, "op %d: %s(channel %d reg %u, phy %d)", k, names[op], ci,
              regs[ci], pn);
    hegel_note (tc, note);

    if (op == 0) {
      if (inited[p]) continue;
      int r = data->gen2_phy_ops->init (gp);
      int want = owner[ci] == -1 ? 0 : -EBUSY;
      HEGEL_ASSERT (r == want, "init returned %d, model says %d (owner %d)", r, want, owner[ci]);
      if (r == 0) {
        owner[ci] = pn;
        inited[p] = true;
        u32 v = sim_reg32 (USBHS_UGCTRL2);
        HEGEL_ASSERT ((v & ch->select_mask) == ph->select_value,
                      "UGCTRL2 field %#x != select value %#x", v & ch->select_mask,
                      ph->select_value);
        HEGEL_ASSERT ((v & ~ch->select_mask) == (ug2_before & ~ch->select_mask),
                      "init changed UGCTRL2 bits outside its channel: %#x -> %#x",
                      ug2_before, v);
      } else {
        HEGEL_ASSERT (sim_reg32 (USBHS_UGCTRL2) == ug2_before, "failed init wrote UGCTRL2");
      }
    } else if (op == 1) {
      if (!inited[p] || powered[p]) continue;
      int r = data->gen2_phy_ops->exit (gp);
      HEGEL_ASSERT (r == 0, "exit returned %d", r);
      inited[p] = false;
      owner[ci] = -1;
    } else if (op == 2) {
      if (!inited[p] || powered[p]) continue;
      int r = data->gen2_phy_ops->power_on (gp);
      u32 ug = sim_reg32 (USBHS_UGCTRL);
      u16 lp = sim_reg16 (USBHS_LPSTS);
      if (!rz) {
        if (ph->select_value != USBHS_UGCTRL2_USB0SEL_HS_USB) {
          HEGEL_ASSERT (r == 0, "non-HS power_on returned %d", r);
          HEGEL_ASSERT (ug == ug_before && lp == lp_before, "non-HS power_on touched registers");
        } else {
          HEGEL_ASSERT (r == (lock ? 0 : -ETIMEDOUT), "power_on returned %d with lock=%d",
                        r, lock);
          HEGEL_ASSERT (!(ug & USBHS_UGCTRL_PLLRESET), "power_on left PLLRESET set");
          HEGEL_ASSERT ((lp & USBHS_LPSTS_SUSPM), "power_on left SUSPM clear");
          if (r == 0)
            HEGEL_ASSERT ((ug & USBHS_UGCTRL_CONNECT), "power_on did not set CONNECT");
        }
      } else {
        HEGEL_ASSERT (r == 0, "rz power_on returned %d", r);
        HEGEL_ASSERT (!(ug & USBHS_UGCTRL_PLLRESET), "rz power_on left PLLRESET set");
        if (ph->select_value == USBHS_UGCTRL2_USB0SEL_HS_USB20)
          HEGEL_ASSERT ((lp & USBHS_LPSTS_SUSPM), "rz power_on left SUSPM clear");
        else
          HEGEL_ASSERT (lp == lp_before, "rz power_on touched LPSTS for a non-HS PHY");
      }
      if (r == 0) powered[p] = true;
    } else {
      if (!powered[p]) continue;
      int r = data->gen2_phy_ops->power_off (gp);
      HEGEL_ASSERT (r == 0, "power_off returned %d", r);
      u32 ug = sim_reg32 (USBHS_UGCTRL);
      u16 lp = sim_reg16 (USBHS_LPSTS);
      if (!rz) {
        if (ph->select_value != USBHS_UGCTRL2_USB0SEL_HS_USB) {
          HEGEL_ASSERT (ug == ug_before && lp == lp_before, "non-HS power_off touched registers");
        } else {
          HEGEL_ASSERT ((ug & USBHS_UGCTRL_PLLRESET), "power_off left PLLRESET clear");
          HEGEL_ASSERT (!(ug & USBHS_UGCTRL_CONNECT), "power_off left CONNECT set");
          HEGEL_ASSERT (!(lp & USBHS_LPSTS_SUSPM), "power_off left SUSPM set");
        }
      } else {
        HEGEL_ASSERT ((ug & USBHS_UGCTRL_PLLRESET), "rz power_off left PLLRESET clear");
        if (ph->select_value == USBHS_UGCTRL2_USB0SEL_HS_USB20)
          HEGEL_ASSERT (!(lp & USBHS_LPSTS_SUSPM), "rz power_off left SUSPM set");
      }
      powered[p] = false;
    }

    HEGEL_ASSERT (drv->lock.held == 0, "spinlock still held (%d) after %s", drv->lock.held,
                  names[op]);
    int held = 0;
    for (int c = 0; c < nch; c++) held += owner[c] != -1;
    HEGEL_ASSERT (usbhs.enabled == held, "USBHS clock enabled %d times, %d channels held",
                  usbhs.enabled, held);
    for (int c = 0; c < nch; c++)
      HEGEL_ASSERT (drv->channels[c].selected_phy == owner[c],
                    "channel %d selected_phy %d, model %d", c, drv->channels[c].selected_phy,
                    owner[c]);
  }
}

int main (void)
{
  hegel_run_test_n (test_ops, 1000);
  return 0;
}
