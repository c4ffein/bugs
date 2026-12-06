/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Shared setup for the r8a779f0-ether-serdes.c tests: a banked MMIO region
** of three 0x400 windows (bank select at +0x3fc of each), a real probe, and
** a poll hook that lets the test decide each poll's outcome.  Include after
** "r8a779f0-ether-serdes.c".
*/
#ifndef SERDES_SETUP_H
#define SERDES_SETUP_H

static struct platform_device sd_pdev;
static struct reset_control sd_rstc;
static hegel_testcase * sd_tc;

/* poll bookkeeping */
static int sd_fail_pct;          /* chance (0..100) a poll fails; 0 = never */
static int sd_nonlink_failed;    /* a poll other than the link-up one failed */
static int sd_link_polls, sd_link_last_ok;

static bool sd_is_link_poll (u32 off, u32 bank)
{ return (off % 0x400) == 0x0004 && bank == 0x300; }

static int sd_poll_hook (u32 off, u32 bank, int n)
{
  (void) n;
  bool fail = sd_fail_pct > 0 && hegel_draw_int (sd_tc, 0, 99) < sd_fail_pct;
  if (sd_is_link_poll (off, bank)) {
    sd_link_polls++;
    sd_link_last_ok = !fail;
  } else if (fail) {
    sd_nonlink_failed++;
  }
  return fail ? -ETIMEDOUT : 0;
}

static void sd_reset_polls (void)
{
  sd_nonlink_failed = 0;
  sd_link_polls = 0;
  sd_link_last_ok = 0;
}

static struct r8a779f0_eth_serdes_drv_data * sd_setup (hegel_testcase * tc)
{
  sd_tc = tc;
  sim_mmio_setup (3 * R8A779F0_ETH_SERDES_OFFSET, 1);
  sim.bank_stride = R8A779F0_ETH_SERDES_OFFSET;
  sim.bank_sel_off = R8A779F0_ETH_SERDES_BANK_SELECT;
  sim.poll_hook = sd_poll_hook;
  sd_fail_pct = 0;
  sd_reset_polls ();
  static struct device_node np;
  memset (&np, 0, sizeof np);
  memset (&sd_rstc, 0, sizeof sd_rstc);
  sim_pdev_init (&sd_pdev, &np);
  sd_pdev.dev.rstc = &sd_rstc;
  int ret = r8a779f0_eth_serdes_probe (&sd_pdev);
  HEGEL_ASSERT (ret == 0, "probe failed: %d", ret);
  struct r8a779f0_eth_serdes_drv_data * dd = sd_pdev.dev.drvdata;
  HEGEL_ASSERT (dd != NULL, "no drvdata");
  return dd;
}

static const int sd_accepted[] = {
  PHY_INTERFACE_MODE_GMII, PHY_INTERFACE_MODE_SGMII, PHY_INTERFACE_MODE_USXGMII,
};

#endif
