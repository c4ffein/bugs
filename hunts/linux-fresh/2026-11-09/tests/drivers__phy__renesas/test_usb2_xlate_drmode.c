/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** phy-rcar-gen3-usb2.c: two pure helpers.
**
** rcar_gen3_get_dr_mode() (differential against a model of its comment):
** over the four PHY indexes, UNKNOWN entries are ignored; if all known
** entries agree the result is that mode, if two disagree it is UNKNOWN; no
** known entry gives UNKNOWN.  Checked through probe too: is_otg_channel iff
** the result is not UNKNOWN.
**
** rcar_gen3_phy_usb2_xlate() (contract): args_count 0 -> PHY 0 (old DTs);
** args_count > 1 -> -ENODEV; args_count 1 -> PHY args[0] if < 4, else
** -ENODEV; never NULL, never out of bounds.
*/
#include "hegel_c.h"
#include "phy-rcar-gen3-usb2.c"
#include "usb2_setup.h"

static void test_dr_mode (hegel_testcase * tc)
{
  usb2_draw_env (tc, 0);
  int modes[4];
  for (int i = 0; i < 4; i++) {
    modes[i] = hegel_draw_int (tc, USB_DR_MODE_UNKNOWN, USB_DR_MODE_OTG);
    env.np.dr_mode_by_phy[i] = modes[i];
  }
  int want = USB_DR_MODE_UNKNOWN;
  bool conflict = false;
  for (int i = 0; i < 4; i++) {
    if (modes[i] == USB_DR_MODE_UNKNOWN) continue;
    if (want == USB_DR_MODE_UNKNOWN) want = modes[i];
    else if (want != modes[i]) conflict = true;
  }
  if (conflict) want = USB_DR_MODE_UNKNOWN;

  enum usb_dr_mode got = rcar_gen3_get_dr_mode (&env.np);
  HEGEL_ASSERT ((int) got == want, "dr_mode %d,%d,%d,%d -> %d, want %d", modes[0], modes[1],
                modes[2], modes[3], got, want);

  int ret = usb2_probe (tc);
  HEGEL_ASSERT (ret == 0, "probe failed: %d", ret);
  HEGEL_ASSERT (env.ch->is_otg_channel == (want != USB_DR_MODE_UNKNOWN),
                "is_otg_channel=%d with dr_mode %d", env.ch->is_otg_channel, want);
  HEGEL_ASSERT (env.pdev.dev.attr_created == (env.ch->is_otg_channel ? 1 : 0),
                "role attribute created %d times", env.pdev.dev.attr_created);
}

static void test_xlate (hegel_testcase * tc)
{
  usb2_draw_env (tc, 0);
  int ret = usb2_probe (tc);
  HEGEL_ASSERT (ret == 0, "probe failed: %d", ret);
  struct of_phandle_args a;
  memset (&a, 0, sizeof a);
  a.np = &env.np;
  a.args_count = hegel_draw_int (tc, 0, MAX_PHANDLE_ARGS);
  a.args[0] = HEGEL_DRAW_BOOL () ? (u32) hegel_draw_int (tc, 0, 5)
                                 : (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  struct phy * p = env.pdev.dev.xlate (&env.pdev.dev, &a);
  HEGEL_ASSERT (p != NULL, "xlate returned NULL");
  struct rcar_gen3_chan * ch = env.ch;
  if (a.args_count == 0)
    HEGEL_ASSERT (p == ch->rphys[PHY_INDEX_BOTH_HC].phy, "args_count 0: wrong PHY");
  else if (a.args_count > 1 || a.args[0] >= NUM_OF_PHYS)
    HEGEL_ASSERT (IS_ERR (p) && PTR_ERR (p) == -ENODEV, "bad args accepted (count %d, %u)",
                  a.args_count, a.args[0]);
  else
    HEGEL_ASSERT (p == ch->rphys[a.args[0]].phy, "args[0]=%u: wrong PHY", a.args[0]);
}

int main (void)
{
  int rc = 0;
  usb2_force_irq = 1;
  rc |= hegel_run_test_result_n (test_dr_mode, 500);
  rc |= hegel_run_test_result_n (test_xlate, 300);
  return rc;
}
