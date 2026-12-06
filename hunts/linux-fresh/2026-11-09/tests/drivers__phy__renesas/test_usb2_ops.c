/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** phy-rcar-gen3-usb2.c: init / exit / power_on / power_off sequences over
** the four PHYs of a channel, after a real probe of a drawn configuration
** (all six SoC data variants, OTG or not, VBUS supply or not, internal VBUS
** regulator or not).
**
** The test plays the PHY core: ->init only on an uninitialized PHY, ->exit
** on an initialized powered-off one, ->power_on on an initialized
** powered-off one, ->power_off on a powered one.  The consumers follow one
** device-tree style: legacy (#phy-cells = 0: PHY 0 for both HCs, + HSUSB)
** or per-controller (OHCI = 1, EHCI = 2, HSUSB = 3).
**
** Invariants after every op:
**   - every op returns 0 (single thread: nothing can be "initializing");
**   - INT_ENABLE: UCOM_INTEN set iff some PHY is initialized; every
**     initialized PHY's interrupt bits set; no other bit of the mask set;
**   - USBCTR.PLL_RST clear while any PHY is powered; set once all are off
**     after a power_off;
**   - the external VBUS supply is enabled once per powered PHY (no
**     underflow), when the channel has one and it is not the internal one;
**   - the channel lock is released and otg_initializing is false;
**   - role_show: -EIO iff not an OTG channel or no OTG-capable PHY
**     (index 0..2) is initialized, else the mode COMMCTRL holds;
**   - the init that brings up the OTG part leaves the channel in host mode
**     iff the ID decision (model of the documented pins) says A-device.
*/
#include "hegel_c.h"
#include "phy-rcar-gen3-usb2.c"
#include "usb2_setup.h"

static void test_ops (hegel_testcase * tc)
{
  usb2_draw_env (tc, 0);
  int ret = usb2_probe (tc);
  HEGEL_ASSERT (ret == 0, "probe failed: %d", ret);
  struct rcar_gen3_chan * ch = env.ch;
  bool ext_vbus = ch->vbus && !ch->otg_internal_reg;
  int vbus_base = ch->vbus ? ch->vbus->enable_count : 0;

  bool legacy = HEGEL_DRAW_BOOL ();
  static const int legacy_phys[] = { PHY_INDEX_BOTH_HC, PHY_INDEX_HSUSB };
  static const int modern_phys[] = { PHY_INDEX_OHCI, PHY_INDEX_EHCI, PHY_INDEX_HSUSB };
  const int * usable = legacy ? legacy_phys : modern_phys;
  int nusable = legacy ? 2 : 3;

  bool inited[NUM_OF_PHYS] = { 0 }, powered[NUM_OF_PHYS] = { 0 };
  bool powered_off_since = false;
  int nops = hegel_draw_int (tc, 1, 25);
  char note[160];
  static const char * names[] = { "init", "exit", "power_on", "power_off" };

  for (int k = 0; k < nops; k++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    int idx = usable[hegel_draw_int (tc, 0, nusable - 1)];
    int op = hegel_draw_int (tc, 0, 3);
    hegel_stop_span (tc, 0);
    if (op == 0 && inited[idx]) continue;
    if (op == 1 && (!inited[idx] || powered[idx])) continue;
    if (op == 2 && (!inited[idx] || powered[idx])) continue;
    if (op == 3 && !powered[idx]) continue;

    bool otg_before = rcar_gen3_is_any_otg_rphy_initialized (ch);
    snprintf (note, sizeof note, "op %d: %s(phy %d)", k, names[op], idx);
    hegel_note (tc, note);
    int r = usb2_call (ch->rphys[idx].phy, op);
    if (r == 1) continue;                       /* op not provided (rz_g1c power ops) */
    HEGEL_ASSERT (r == 0, "%s(phy %d) returned %d", names[op], idx, r);

    if (op == 0) inited[idx] = true;
    if (op == 1) inited[idx] = false;
    if (op == 2) { powered[idx] = true; powered_off_since = false; }
    if (op == 3) { powered[idx] = false; powered_off_since = true; }

    HEGEL_ASSERT (ch->lock.held == 0, "lock held (%d) after %s", ch->lock.held, names[op]);
    HEGEL_ASSERT (!ch->otg_initializing, "otg_initializing left set after %s", names[op]);

    /* INT_ENABLE */
    u32 ie = sim_reg32 (USB2_INT_ENABLE);
    bool any_init = false;
    u32 want_bits = 0;
    for (int i = 0; i < NUM_OF_PHYS; i++)
      if (inited[i]) { any_init = true; want_bits |= ch->rphys[i].int_enable_bits; }
    HEGEL_ASSERT (!!(ie & USB2_INT_ENABLE_UCOM_INTEN) == any_init,
                  "UCOM_INTEN=%d with any_initialized=%d (INT_ENABLE %#x)",
                  !!(ie & USB2_INT_ENABLE_UCOM_INTEN), any_init, ie);
    HEGEL_ASSERT ((ie & want_bits) == want_bits,
                  "an initialized PHY's interrupt is disabled: INT_ENABLE %#x, want %#x", ie,
                  want_bits);
    u32 all_bits = USB2_INT_ENABLE_UCOM_INTEN | USB2_INT_ENABLE_USBH_INTA_EN |
                   USB2_INT_ENABLE_USBH_INTB_EN;
    HEGEL_ASSERT ((ie & all_bits & ~(want_bits | USB2_INT_ENABLE_UCOM_INTEN)) == 0,
                  "an interrupt of no initialized PHY is enabled: INT_ENABLE %#x", ie);

    /* PLL reset */
    bool any_pow = false;
    int npow = 0;
    for (int i = 0; i < NUM_OF_PHYS; i++) if (powered[i]) { any_pow = true; npow++; }
    u32 usbctr = sim_reg32 (USB2_USBCTR);
    if (any_pow)
      HEGEL_ASSERT (!(usbctr & USB2_USBCTR_PLL_RST), "PLL_RST set while %d PHYs powered", npow);
    else if (powered_off_since)
      HEGEL_ASSERT ((usbctr & USB2_USBCTR_PLL_RST), "PLL_RST clear with every PHY off");

    /* VBUS supply refcount */
    if (ext_vbus) {
      HEGEL_ASSERT (ch->vbus->underflow == 0, "VBUS regulator disabled more than enabled");
      HEGEL_ASSERT (ch->vbus->enable_count == vbus_base + npow,
                    "VBUS enable count %d, want %d (%d powered)", ch->vbus->enable_count,
                    vbus_base + npow, npow);
    }

    /* role attribute */
    char buf[64] = { 0 };
    ssize_t s = role_show (&env.pdev.dev, NULL, buf);
    bool otg_now = rcar_gen3_is_any_otg_rphy_initialized (ch);
    if (!ch->is_otg_channel || !otg_now) {
      HEGEL_ASSERT (s == -EIO, "role_show returned %zd, want -EIO", s);
    } else {
      HEGEL_ASSERT (s > 0, "role_show returned %zd", s);
      HEGEL_ASSERT (!strcmp (buf, usb2_hw_is_host () ? "host\n" : "peripheral\n"),
                    "role_show says '%s' but COMMCTRL says host=%d", buf, usb2_hw_is_host ());
    }

    /* OTG bring-up: device recognition */
    if (op == 0 && ch->is_otg_channel && !otg_before && ch->rphys[idx].int_enable_bits) {
      bool id = usb2_model_check_id (ch);
      HEGEL_ASSERT (usb2_hw_is_host () == !id,
                    "after OTG init host=%d but ID decision says B-device=%d",
                    usb2_hw_is_host (), id);
      HEGEL_ASSERT (ch->extcon_host == !id, "extcon_host=%d disagrees with mode",
                    ch->extcon_host);
    }
  }
}

int main (void)
{
  usb2_force_irq = 1;
  hegel_run_test_n (test_ops, 1000);
  return 0;
}
