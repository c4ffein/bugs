/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** phy-rzg3e-usb3.c: rzg3e_phy_usb3_init() register effects, from drawn
** initial register contents.
**
** Properties:
**   - returns 0 iff RAMCTRL reports SRAM_INIT_DONE (else -ETIMEDOUT);
**   - read-modify-write fields keep every bit outside the field:
**     PRMCTRL5_R[2:1] = 2, PRMCTRL6_R[2:0] = 7, UTMICTRL2 MODE bits set and
**     CTRL bits cleared;
**   - TEST_RESET: first write asserts PHY_RESET + PORTRESET0 (+ _CTRL) with
**     SIDDQ cleared, second releases PHY_RESET and PORTRESET0, last is 0;
**   - fixed writes: CREGCTRL = PARA_SEL, CLKCTRL = MPLLA_SSC_EN,
**     LANECONFIG0 = 0xd; on success RSTCTRL ends 0 and RAMCTRL = EXT_LD_DONE;
**   - with skip_reinit set (after a resume) init writes nothing.
*/
#include "hegel_c.h"
#include "phy-rzg3e-usb3.c"

static void test_init (hegel_testcase * tc)
{
  sim_mmio_setup (0x1100, 0);
  static struct platform_device pdev;
  static struct device_node np;
  static struct reset_control rstc;
  memset (&np, 0, sizeof np);
  memset (&rstc, 0, sizeof rstc);
  sim_pdev_init (&pdev, &np);
  pdev.dev.rstc = &rstc;
  int ret = rzg3e_phy_usb3_probe (&pdev);
  HEGEL_ASSERT (ret == 0, "probe failed: %d", ret);
  struct rz_usb3 * r = pdev.dev.drvdata;
  struct phy * p = sim_last_phy;
  HEGEL_ASSERT (p && phy_get_drvdata (p) == r, "PHY not linked to driver data");

  u32 utmi0 = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  u32 prm5 = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  u32 prm6 = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  u32 rst0 = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  bool sram = HEGEL_DRAW_BOOL ();
  u32 ram0 = ((u32) hegel_draw_u64 (tc, 0, UINT32_MAX) & ~USB3_TEST_RAMCTRL_SRAM_INIT_DONE)
             | (sram ? USB3_TEST_RAMCTRL_SRAM_INIT_DONE : 0);
  sim_set32 (USB3_TEST_UTMICTRL2, utmi0);
  sim_set32 (USB3_TEST_PRMCTRL5_R, prm5);
  sim_set32 (USB3_TEST_PRMCTRL6_R, prm6);
  sim_set32 (USB3_TEST_RESET, rst0);
  sim_set32 (USB3_TEST_RAMCTRL, ram0);
  r->skip_reinit = hegel_draw_int (tc, 0, 3) == 0;
  bool skip = r->skip_reinit;
  int log0 = sim.nlog;

  ret = p->ops->init (p);
  if (skip) {
    HEGEL_ASSERT (ret == 0, "skipped init returned %d", ret);
    for (int i = log0; i < sim.nlog; i++)
      HEGEL_ASSERT (!sim.log[i].is_write, "skip_reinit init wrote %#x", sim.log[i].off);
    return;
  }
  HEGEL_ASSERT (ret == (sram ? 0 : -ETIMEDOUT), "init returned %d with SRAM done=%d", ret, sram);

  u32 m5 = USB3_TEST_PRMCTRL5_R_TXPREEMPAMPTUNE0_MASK, m6 = USB3_TEST_PRMCTRL6_R_OTGTUNE0_MASK;
  u32 v5 = sim_reg32 (USB3_TEST_PRMCTRL5_R), v6 = sim_reg32 (USB3_TEST_PRMCTRL6_R);
  HEGEL_ASSERT ((v5 & ~m5) == (prm5 & ~m5) && FIELD_GET (m5, v5) == 2,
                "PRMCTRL5_R %#x -> %#x", prm5, v5);
  HEGEL_ASSERT ((v6 & ~m6) == (prm6 & ~m6) && FIELD_GET (m6, v6) == 7,
                "PRMCTRL6_R %#x -> %#x", prm6, v6);
  u32 cm = USB3_TEST_UTMICTRL2_CTRL_MASK, mm = USB3_TEST_UTMICTRL2_MODE_MASK;
  u32 vu = sim_reg32 (USB3_TEST_UTMICTRL2);
  HEGEL_ASSERT ((vu & mm) == mm && (vu & cm) == 0 && (vu & ~(cm | mm)) == (utmi0 & ~(cm | mm)),
                "UTMICTRL2 %#x -> %#x", utmi0, vu);

  u32 rw[8]; int nrw = 0;
  for (int i = log0; i < sim.nlog; i++)
    if (sim.log[i].is_write && sim.log[i].off == USB3_TEST_RESET && nrw < 8)
      rw[nrw++] = sim.log[i].val;
  HEGEL_ASSERT (nrw == 3, "%d writes to TEST_RESET, want 3", nrw);
  u32 asrt = USB3_TEST_RESET_PORTRESET0_CTRL | USB3_TEST_RESET_PHY_RESET |
             USB3_TEST_RESET_PORTRESET0;
  HEGEL_ASSERT ((rw[0] & asrt) == asrt && !(rw[0] & USB3_TEST_RESET_SIDDQ),
                "first TEST_RESET write %#x", rw[0]);
  HEGEL_ASSERT (!(rw[1] & (USB3_TEST_RESET_PHY_RESET | USB3_TEST_RESET_PORTRESET0)) &&
                (rw[1] & USB3_TEST_RESET_PORTRESET0_CTRL) && !(rw[1] & USB3_TEST_RESET_SIDDQ),
                "second TEST_RESET write %#x", rw[1]);
  HEGEL_ASSERT (rw[2] == 0 && sim_reg32 (USB3_TEST_RESET) == 0, "TEST_RESET not released");

  HEGEL_ASSERT (sim_reg32 (USB3_TEST_CREGCTRL) == USB3_TEST_CREGCTRL_PARA_SEL, "CREGCTRL");
  HEGEL_ASSERT (sim_reg32 (USB3_TEST_CLKCTRL) == USB3_TEST_CLKCTRL_MPLLA_SSC_EN, "CLKCTRL");
  HEGEL_ASSERT (sim_reg32 (USB3_TEST_LANECONFIG0) == USB3_TEST_LANECONFIG0_DEFAULT, "LANECONFIG0");
  if (sram) {
    HEGEL_ASSERT (sim_reg32 (USB3_TEST_RSTCTRL) == 0, "RSTCTRL %#x after success",
                  sim_reg32 (USB3_TEST_RSTCTRL));
    HEGEL_ASSERT (sim_reg32 (USB3_TEST_RAMCTRL) == USB3_TEST_RAMCTRL_SRAM_EXT_LD_DONE,
                  "RAMCTRL %#x after success", sim_reg32 (USB3_TEST_RAMCTRL));
  }
}

int main (void)
{
  hegel_run_test_n (test_init, 500);
  return 0;
}
