/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** phy-rcar-gen2.c: rcar_gen2_phy_probe() against drawn device trees.
**
** Property 1 (contract): probe returns 0 only when it registered a PHY
** provider and set the driver data, and only when every channel child had a
** valid "reg" (< the SoC data's num_channels).  Probe's "Invalid reg"
** branch logs an error and returns `error`, which is 0 when the property
** was read fine but is out of range: a reg beyond the table yields a
** "successful" probe with no provider.
**
** Property 2 (boundary): a channel probe accepts selects something
** (select_mask != 0).  pci_select_value / select_mask have entries for
** channels 0 and 2 only; reg = 1 is in range of ARRAY_SIZE but its row is
** all zeros.
*/
#include "hegel_c.h"
#include "phy-rcar-gen2.c"

static struct device_node * gen_tree (hegel_testcase * tc, int * all_valid,
                                      const struct rcar_gen2_phy_data * data)
{
  struct device_node * np = hegel_alloc (tc, sizeof *np);
  np->name = "usb-phy";
  np->available = true;
  int n = hegel_draw_int (tc, 0, 4);
  *all_valid = 1;
  for (int i = 0; i < n; i++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    struct device_node * c = hegel_alloc (tc, sizeof *c);
    c->name = "channel";
    c->available = true;
    int kind = hegel_draw_int (tc, 0, 9);       /* 0: no reg, 1: empty reg, else value */
    if (kind == 0) {
      *all_valid = 0;
    } else if (kind == 1) {
      sim_of_add_prop (c, "reg", false, 0);
      *all_valid = 0;
    } else {
      u32 reg = (u32) hegel_draw_int (tc, 0, 5);
      sim_of_add_prop (c, "reg", true, reg);
      if (reg >= data->num_channels) *all_valid = 0;
    }
    np->children[np->nchildren++] = c;
    hegel_stop_span (tc, 0);
  }
  return np;
}

static void test_probe_contract (hegel_testcase * tc)
{
  const struct rcar_gen2_phy_data * data =
    HEGEL_DRAW_BOOL () ? &rcar_gen2_usb_phy_data : &rz_g1c_usb_phy_data;
  int all_valid;
  struct device_node * np = gen_tree (tc, &all_valid, data);

  sim_mmio_setup (0x100, 0);
  static struct platform_device pdev;
  static struct clk usbhs;
  memset (&usbhs, 0, sizeof usbhs);
  sim_pdev_init (&pdev, np);
  pdev.dev.match_data = data;
  pdev.dev.clks[0].name = "usbhs";
  pdev.dev.clks[0].clk = &usbhs;
  pdev.dev.nclks = 1;

  char note[128];
  snprintf (note, sizeof note, "children=%d all_valid=%d num_channels=%u",
            np->nchildren, all_valid, data->num_channels);
  hegel_note (tc, note);
  for (int i = 0; i < np->nchildren; i++) {
    u32 reg = 0;
    int e = of_property_read_u32 (np->children[i], "reg", &reg);
    snprintf (note, sizeof note, "  child %d: read=%d reg=%u", i, e, reg);
    hegel_note (tc, note);
  }

  int ret = rcar_gen2_phy_probe (&pdev);
  snprintf (note, sizeof note, "probe returned %d", ret);
  hegel_note (tc, note);

  HEGEL_ASSERT (ret <= 0, "probe returned positive %d", ret);
  if (ret == 0) {
    HEGEL_ASSERT (pdev.dev.provider_registered,
                  "probe returned 0 but registered no PHY provider");
    HEGEL_ASSERT (pdev.dev.drvdata != NULL, "probe returned 0 but set no driver data");
    HEGEL_ASSERT (all_valid,
                  "probe returned 0 although a channel's reg was missing or out of range");
  } else {
    HEGEL_ASSERT (!all_valid || ret == -ENOMEM,
                  "probe failed (%d) on a valid tree", ret);
  }
}

static void test_probe_channel_selects (hegel_testcase * tc)
{
  const struct rcar_gen2_phy_data * data = &rcar_gen2_usb_phy_data;
  int all_valid;
  struct device_node * np = gen_tree (tc, &all_valid, data);
  hegel_assume (tc, all_valid && np->nchildren > 0);

  sim_mmio_setup (0x100, 0);
  static struct platform_device pdev;
  static struct clk usbhs;
  memset (&usbhs, 0, sizeof usbhs);
  sim_pdev_init (&pdev, np);
  pdev.dev.match_data = data;
  pdev.dev.clks[0].name = "usbhs";
  pdev.dev.clks[0].clk = &usbhs;
  pdev.dev.nclks = 1;

  int ret = rcar_gen2_phy_probe (&pdev);
  HEGEL_ASSERT (ret == 0, "probe failed (%d) on a valid tree", ret);
  struct rcar_gen2_phy_driver * drv = pdev.dev.drvdata;
  for (int i = 0; i < drv->num_channels; i++) {
    u32 reg = 0;
    of_property_read_u32 (np->children[i], "reg", &reg);
    char note[96];
    snprintf (note, sizeof note, "channel %d reg=%u select_mask=%#x values=%#x,%#x", i, reg,
              drv->channels[i].select_mask, drv->channels[i].phys[0].select_value,
              drv->channels[i].phys[1].select_value);
    hegel_note (tc, note);
    HEGEL_ASSERT (drv->channels[i].select_mask != 0,
                  "probe accepted channel reg=%u whose select mask is 0 (selects nothing)", reg);
  }
}

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_probe_contract, 1000);
  rc |= hegel_run_test_result_n (test_probe_channel_selects, 500);
  return rc;
}
