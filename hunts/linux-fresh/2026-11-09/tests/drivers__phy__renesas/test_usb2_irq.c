/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** phy-rcar-gen3-usb2.c: rcar_gen3_phy_usb2_irq() on an OTG channel.
**
** Properties, over a drawn sequence of interrupts (status word, runtime-PM
** state, ID / VBUS pin changes), fired before and/or after the OTG part is
** initialized (the line is IRQF_SHARED, so the handler can run any time):
**   - returns IRQ_HANDLED iff the device is not runtime-suspended and the
**     status has one of the variant's OTG interrupt bits; IRQ_NONE leaves
**     COMMCTRL alone;
**   - a handled interrupt acknowledges OBINTSTA (all ones on vblvl
**     variants, the OTG bits otherwise) and leaves the channel in host
**     mode iff the ID decision (model of the documented pins) is A-device;
**   - on vblvl variants the VBLVL field ends 0 when VBSTA reads the default
**     (2) and 2 otherwise;
**   - runtime-PM usage count and the lock are balanced.
*/
#include "hegel_c.h"
#include "phy-rcar-gen3-usb2.c"
#include "usb2_setup.h"

static void test_irq (hegel_testcase * tc)
{
  usb2_draw_env (tc, 1);
  int ret = usb2_probe (tc);
  HEGEL_ASSERT (ret == 0, "probe failed: %d", ret);
  struct rcar_gen3_chan * ch = env.ch;
  struct device * dev = &env.pdev.dev;
  HEGEL_ASSERT (dev->irq_handler != NULL, "no irq handler registered");

  int init_at = hegel_draw_int (tc, 0, 3);    /* before which interrupt the PHY is set up */
  int n = hegel_draw_int (tc, 1, 6);
  for (int k = 0; k < n; k++) {
    if (k == init_at) {
      int idx = hegel_draw_int (tc, PHY_INDEX_BOTH_HC, PHY_INDEX_EHCI);
      ret = ch->rphys[idx].phy->ops->init (ch->rphys[idx].phy);
      HEGEL_ASSERT (ret == 0, "init returned %d", ret);
    }
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    u32 adp = sim_reg32 (USB2_ADPCTRL) & ~(USB2_ADPCTRL_IDDIG | USB2_ADPCTRL_VBUSVALID);
    sim_set32 (USB2_ADPCTRL, adp | ((u32) hegel_draw_int (tc, 0, 3) << 18));
    u32 line = sim_reg32 (USB2_LINECTRL1) & ~USB2_LINECTRL1_USB2_IDMON;
    sim_set32 (USB2_LINECTRL1, line | (u32) hegel_draw_int (tc, 0, 1));
    u32 vb = sim_reg32 (USB2_VBCTRL) & ~USB2_VBCTRL_VBSTA_MASK;
    sim_set32 (USB2_VBCTRL, vb | ((u32) hegel_draw_int (tc, 0, 15) << 28));
    u32 status = HEGEL_DRAW_BOOL () ? ch->phy_data->obint_enable_bits
                                    : (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
    sim_set32 (USB2_OBINTSTA, status);
    dev->rpm_suspended = hegel_draw_int (tc, 0, 4) == 0;
    hegel_stop_span (tc, 0);

    u32 comm_before = sim_reg32 (USB2_COMMCTRL);
    int usage_before = dev->rpm_usage;
    char note[128];
    snprintf (note, sizeof note, "irq %d: status=%#x suspended=%d adp=%#x line=%#x", k, status,
              dev->rpm_suspended, sim_reg32 (USB2_ADPCTRL), sim_reg32 (USB2_LINECTRL1));
    hegel_note (tc, note);

    int r = dev->irq_handler (42, dev->irq_data);
    if (ch->work.pending) sim_run_work (&ch->work);

    bool want = !dev->rpm_suspended && (status & ch->phy_data->obint_enable_bits);
    HEGEL_ASSERT (r == (want ? IRQ_HANDLED : IRQ_NONE), "handler returned %d, want %d", r, want);
    HEGEL_ASSERT (dev->rpm_usage == usage_before && dev->rpm_usage_underflow == 0,
                  "runtime PM usage %d -> %d", usage_before, dev->rpm_usage);
    HEGEL_ASSERT (ch->lock.held == 0, "lock held after irq");
    if (!want) {
      HEGEL_ASSERT (sim_reg32 (USB2_COMMCTRL) == comm_before, "IRQ_NONE changed COMMCTRL");
      continue;
    }
    u32 ack = sim_reg32 (USB2_OBINTSTA);
    HEGEL_ASSERT (ack == (ch->phy_data->vblvl_ctrl ? USB2_OBINTSTA_CLEAR
                                                   : ch->phy_data->obint_enable_bits),
                  "OBINTSTA acknowledged with %#x", ack);
    bool id = usb2_model_check_id (ch);
    HEGEL_ASSERT (usb2_hw_is_host () == !id, "after irq host=%d, ID decision B-device=%d",
                  usb2_hw_is_host (), id);
    if (ch->phy_data->vblvl_ctrl) {
      u32 v = sim_reg32 (USB2_VBCTRL);
      u32 lvl = (u32) FIELD_GET (USB2_VBCTRL_VBLVL_MASK, v);
      u32 sta = (u32) FIELD_GET (USB2_VBCTRL_VBSTA_MASK, v);
      HEGEL_ASSERT (lvl == (sta == USB2_VBCTRL_VBSTA_DEFAULT ? 0u : 2u),
                    "VBLVL=%u with VBSTA=%u", lvl, sta);
    }
  }
}

int main (void)
{
  usb2_force_irq = 1;
  hegel_run_test_n (test_irq, 1000);
  return 0;
}
