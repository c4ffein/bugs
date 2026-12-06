/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rbtx4927_mem_setup / rbtx4927_clock_init / rbtx4937_clock_init
** (arch/mips/txx9/rbtx4927/setup.c), CONFIG_PCI off.
**
** Properties, for any CCFG register value and any CRIR product code:
**  - (contract) exactly one SoC setup runs: tx4927_setup when the product
**    code is 0x4927, tx4938_setup otherwise; the restart hook is installed;
**    the ISA io port base is KSEG1 (+ offset 0 without PCI);
**  - (model, from the tables in the functions' comments, written here
**    independently of the code) the CPU clock is the one the PCIDIVMODE
**    straps select: TX4927 [12:11]: 00/10 -> 166 MHz, 01/11 -> 200 MHz;
**    TX4937 [12:10]: 000/001 -> 266, 010/011 -> 300, 100/101 -> 333 MHz;
**  - (physics) for the strap values the comments list, CPU clock / PCI
**    divider is 33 or 66 MHz (within 1%), which is the ASSUMPTION the
**    comments state. */
#include "hegel_c.h"
#include <stdlib.h>
#include <string.h>
#include "arch/mips/txx9/rbtx4927/setup.c"
#include "rbtx_setup_stubs.h"

static void test_setup_clock (hegel_testcase * tc)
{
  char buf[160];
  fake_mmio_reset ();
  st_reset ();
  mips_io_port_base = 0;

  unsigned pcode = st_draw_pcode (tc);
  st_set_ccfg (tc, pcode);
  uint64_t ccfg = fake_mmio_get ((uintptr_t) &tx4927_ccfgptr->ccfg);
  snprintf (buf, sizeof buf, "pcode 0x%04x, ccfg 0x%016llx", pcode, (unsigned long long) ccfg);
  hegel_note (tc, buf);

  rbtx4927_mem_setup ();

  int is4927 = pcode == 0x4927;
  HEGEL_ASSERT (st_tx4927_setup == is4927 && st_tx4938_setup == !is4927,
                "pcode 0x%04x: tx4927_setup x%d, tx4938_setup x%d", pcode,
                st_tx4927_setup, st_tx4938_setup);
  HEGEL_ASSERT (_machine_restart == toshiba_rbtx4927_restart, "restart hook not installed");
  HEGEL_ASSERT (mips_io_port_base == KSEG1, "io port base 0x%lx", mips_io_port_base);

  unsigned expect;
  double div = 0;          /* 0: strap value outside the comment's table */
  if (is4927) {
    unsigned m = (unsigned) (ccfg >> 11) & 3;
    static const unsigned clk[4] = { 166666666, 200000000, 166666666, 200000000 };
    static const double d[4] = { 2.5, 3, 5, 6 };
    expect = clk[m];
    div = d[m];
  } else {
    unsigned m = (unsigned) (ccfg >> 10) & 7;
    static const unsigned clk[8] = { 266666666, 266666666, 300000000, 300000000,
                                     333333333, 333333333, 333333333, 333333333 };
    static const double d[8] = { 8, 4, 9, 4.5, 10, 5, 0, 0 };
    expect = clk[m];
    div = d[m];
  }
  HEGEL_ASSERT (txx9_cpu_clock == expect, "pcode 0x%04x ccfg 0x%llx: cpu clock %u, expected %u",
                pcode, (unsigned long long) ccfg, txx9_cpu_clock, expect);
  if (div != 0) {
    double pci = txx9_cpu_clock / div;
    int ok = (pci > 33333333 * 0.99 && pci < 33333333 * 1.01)
             || (pci > 66666666 * 0.99 && pci < 66666666 * 1.01);
    HEGEL_ASSERT (ok, "cpu %u / %.1f = %.0f Hz PCI, neither 33 nor 66 MHz", txx9_cpu_clock,
                  div, pci);
  }
}

int main (void)
{
  hegel_run_test_n (test_setup_clock, 1000);
  return 0;
}
