/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/math/cordic.c  cordic_calc_iq(), with its argument built
**            the way the b43 callers build it:
**            drivers/net/wireless/broadcom/b43/phy_n.c:1561 and
**            b43/phy_lp.c:1789, `cordic_calc_iq (CORDIC_FIXED (x))`
** Property:  a caller that holds an angle of `deg` whole degrees in x and
**            passes CORDIC_FIXED (x), as those two call sites do, gets back
**            the point for `deg` degrees.  x is tried in both units a
**            caller could mean: plain degrees, and 16.16 fixed point
**            (deg << 16, the unit b43 computes its per-sample rotation in,
**            phy_n.c:1557 and phy_lp.c:1772)
** Contract:  include/linux/cordic.h:44 ("@theta: angle in degrees") against
**            cordic.c:58, which converts its argument to 16.16 itself.  The
**            two brcmsmac callers pass plain degrees (phy_n.c:23057-23062,
**            phy_lcn.c:3361-3366) and get a tone (test_tone_sample_scaled.c);
**            the two b43 callers wrap the argument in CORDIC_FIXED first.
**            One convention has to hold for all four
** Inputs:    deg: 0..359; unit: degrees or 16.16
** Would catch: exactly that mismatch: CORDIC_FIXED (x) has its low 16 bits
**            clear and cordic.c:58 shifts the other 16 out, so the function
**            computes the point for 0 degrees whatever x was, in either
**            unit, and every sample of the "tone" is the same
** Expected:  RED, by reading (wiki suspect 2), shrunk to deg = 1 held as
**            16.16 (q = 0 where 65536 * sin (1 degree) = 1143.8).  16.16 is
**            the simpler value of the unit draw on purpose: it is the unit
**            both b43 callers really hold their angle in (phy_lp.c:1772,
**            phy_n.c:1557), so the shrunk case is the call they make; plain
**            degrees fails the same way and is only reported if 16.16 passes.
** Artifact risk: the defect this shows is at the b43 call sites, not inside
**            cordic.c: cordic_calc_iq () does what its header says when
**            given degrees (test_iq_vs_libm.c).  It is kept because the
**            function's argument convention is the contract under test and
**            half of its callers break it; a reviewer scoring cordic.c
**            alone should count this as a caller bug, and should know that
**            other defects on the same two b43 paths (wiki suspect 3) hide
**            it today.  No b43 code is compiled or reproduced: the test
**            only applies the header's own CORDIC_FIXED to x. */
#include "common.h"

static void test_caller_fixed_theta (hegel_testcase *tc)
{
  int  deg      = hegel_draw_int (tc, 0, 359);
  bool as_fixed = !hegel_draw_bool (tc);          /* false shrinks first: 16.16 */
  s32  x        = as_fixed ? deg * 65536 : deg;   /* the caller's angle variable */

  struct cordic_iq got = cordic_calc_iq (CORDIC_FIXED (x));

  double want_i = cordic_t_ref_i (deg);
  double want_q = cordic_t_ref_q (deg);

  HEGEL_ASSERT (fabs ((double) got.i - want_i) <= CORDIC_T_TOL,
                "%d degrees held as %s, passed as CORDIC_FIXED (x): i=%d, but 65536*cos=%.2f",
                deg, as_fixed ? "16.16" : "plain degrees", got.i, want_i);
  HEGEL_ASSERT (fabs ((double) got.q - want_q) <= CORDIC_T_TOL,
                "%d degrees held as %s, passed as CORDIC_FIXED (x): q=%d, but 65536*sin=%.2f",
                deg, as_fixed ? "16.16" : "plain degrees", got.q, want_q);
}

int main (void)
{
  hegel_run_test_n (test_caller_fixed_theta, 500);
  return 0;
}
