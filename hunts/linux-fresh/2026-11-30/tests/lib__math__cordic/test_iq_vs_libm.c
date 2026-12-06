/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/math/cordic.c  cordic_calc_iq()
** Property:  for theta in whole degrees, cordic_calc_iq (theta) is within
**            CORDIC_T_TOL (32, of 65536) of (2^16 cos theta, 2^16 sin theta)
**            as libm computes them
** Contract:  include/linux/cordic.h:47-53 kernel-doc ("The real part is
**            essentially the cosine of the angle and the imaginary part is
**            the sine of the angle. The returned values are scaled by 2^16
**            ... Passed values outside this range are converted"); callers
**            brcmsmac phy_n.c:23062 and phy_lcn.c:3366 pass an angle that
**            starts at 0 and grows by a fixed rotation per sample, never
**            wrapped, and load the result into the sample-play table
** Inputs:    theta: half the cases in the documented -180..180, half in
**            -32587..32587 (every angle whose range conversion fits in s32,
**            see CORDIC_T_SAFE_MAX; in-tree callers reach 15042); quarter
**            turns +-1 and the ends of the range drawn on purpose
** Would catch: a wrong quadrant or sign after the +-180 fold (cordic.c:63-69);
**            an arctan table entry off; a lost iteration; the gain constant
**            not matching the iteration count; a fold that is wrong only for
**            negative angles (C's % keeps the sign of the dividend)
** Artifact risk: the tolerance is derived by hand (common.h), not measured:
**            if it is too tight the failing case shows an error of a few
**            tens, where a real defect shows hundreds or more.  libm is the
**            model; its own error (< 1e-10 here) is irrelevant. */
#include "common.h"

static void test_iq_vs_libm (hegel_testcase *tc)
{
  bool documented = hegel_draw_bool (tc);
  s32  lim        = documented ? 180 : CORDIC_T_SAFE_MAX;
  s32  theta      = cordic_t_draw_theta (tc, -lim, lim);

  struct cordic_iq got = cordic_calc_iq (theta);

  double want_i = cordic_t_ref_i (theta);
  double want_q = cordic_t_ref_q (theta);

  HEGEL_ASSERT (fabs ((double) got.i - want_i) <= CORDIC_T_TOL,
                "theta=%d: i=%d, but 65536*cos(theta)=%.2f (q=%d, 65536*sin=%.2f)",
                theta, got.i, want_i, got.q, want_q);
  HEGEL_ASSERT (fabs ((double) got.q - want_q) <= CORDIC_T_TOL,
                "theta=%d: q=%d, but 65536*sin(theta)=%.2f (i=%d, 65536*cos=%.2f)",
                theta, got.q, want_q, got.i, want_i);
}

int main (void)
{
  hegel_run_test_n (test_iq_vs_libm, 3000);
  return 0;
}
