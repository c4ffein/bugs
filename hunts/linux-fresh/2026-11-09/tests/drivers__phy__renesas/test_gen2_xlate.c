/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** phy-rcar-gen2.c: rcar_gen2_phy_xlate() contract.
**   - before probe set the driver data: -EINVAL;
**   - a phandle naming one of the provider's channel nodes with args[0] < 2
**     returns that channel's PHY args[0];
**   - an unknown node or args[0] >= 2 returns -ENODEV; never a NULL or an
**     out-of-bounds read (ASan) for any args[0] / args_count.
*/
#include "hegel_c.h"
#include "phy-rcar-gen2.c"

static void test_xlate (hegel_testcase * tc)
{
  int nch = hegel_draw_int (tc, 0, 3);
  struct device_node * np = hegel_alloc (tc, sizeof *np);
  np->available = true;
  for (int i = 0; i < nch; i++) {
    struct device_node * c = hegel_alloc (tc, sizeof *c);
    c->available = true;
    sim_of_add_prop (c, "reg", true, (u32) (i == 1 ? 2 : 0));
    np->children[np->nchildren++] = c;
  }
  struct device_node * stranger = hegel_alloc (tc, sizeof *stranger);

  sim_mmio_setup (0x100, 0);
  static struct platform_device pdev;
  static struct clk usbhs;
  sim_pdev_init (&pdev, np);
  pdev.dev.match_data = &rcar_gen2_usb_phy_data;
  pdev.dev.clks[0].name = "usbhs";
  pdev.dev.clks[0].clk = &usbhs;
  pdev.dev.nclks = 1;

  bool probed = HEGEL_DRAW_BOOL ();
  if (probed) {
    int ret = rcar_gen2_phy_probe (&pdev);
    HEGEL_ASSERT (ret == 0, "probe failed (%d)", ret);
  }

  struct of_phandle_args args;
  memset (&args, 0, sizeof args);
  int which = hegel_draw_int (tc, -1, nch);       /* -1, nch: not one of ours */
  args.np = (which >= 0 && which < nch) ? np->children[which] : stranger;
  args.args_count = hegel_draw_int (tc, 0, MAX_PHANDLE_ARGS);
  args.args[0] = HEGEL_DRAW_BOOL () ? (u32) hegel_draw_int (tc, 0, 3)
                                    : (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  char note[96];
  snprintf (note, sizeof note, "probed=%d nch=%d which=%d args0=%u", probed, nch, which,
            args.args[0]);
  hegel_note (tc, note);

  struct phy * p = rcar_gen2_phy_xlate (&pdev.dev, &args);
  HEGEL_ASSERT (p != NULL, "xlate returned NULL");
  if (!probed) {
    HEGEL_ASSERT (IS_ERR (p) && PTR_ERR (p) == -EINVAL, "xlate before probe: %ld",
                  IS_ERR (p) ? PTR_ERR (p) : 0L);
    return;
  }
  struct rcar_gen2_phy_driver * drv = pdev.dev.drvdata;
  if (which >= 0 && which < nch && args.args[0] < 2) {
    HEGEL_ASSERT (p == drv->channels[which].phys[args.args[0]].phy,
                  "xlate returned the wrong PHY");
  } else {
    HEGEL_ASSERT (IS_ERR (p) && PTR_ERR (p) == -ENODEV, "xlate accepted bad args (%ld)",
                  IS_ERR (p) ? PTR_ERR (p) : 0L);
  }
}

int main (void)
{
  hegel_run_test_n (test_xlate, 500);
  return 0;
}
