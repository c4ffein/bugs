/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/math/cordic.c  cordic_calc_iq()
** Property:  for EVERY s32 theta, cordic_calc_iq (theta) is within
**            CORDIC_T_TOL of (2^16 cos theta, 2^16 sin theta): the same
**            property as test_iq_vs_libm.c, over the whole argument type
** Contract:  include/linux/cordic.h:44 ("@theta: angle in degrees") and
**            :51-53 ("Passed values outside this range are converted before
**            doing the actual calculation"): no upper limit on theta is
**            documented, and the parameter is an s32
** Inputs:    theta: any s32; a third of the cases within 200 degrees of
**            +-32680, where the 16.16 form of the angle stops fitting
** Would catch: the conversion to 16.16 fixed point happening BEFORE the
**            reduction modulo 360 (cordic.c:58 then :60): theta << 16 keeps
**            only the low 16 bits of theta, and theta + 180 in 16.16 wraps
**            from 32588 degrees on, so the reduced angle is no longer
**            theta modulo 360
** Expected:  RED, by reading (wiki suspect 1).  E.g. theta = 32588 is 188
**            degrees modulo 360 (q = -9121), but (32588 + 180) << 16 wraps
**            to -32768 << 16, the fold yields -8 degrees with the sign
**            flipped: q = +9121.
** Artifact risk: this is a contract reading, not a reachable failure: no
**            in-tree caller passes more than 15042 degrees (see common.h),
**            and with -fwrapv the wrap is defined behaviour, not UB.  A
**            maintainer may answer "callers must stay below 2^15 degrees";
**            the header does not say so today.  The green half of the
**            domain is test_iq_vs_libm.c; keep the two apart when triaging. */
#include "common.h"

static void test_iq_any_theta_converted (hegel_testcase *tc)
{
  s32 theta;

  if (hegel_draw_int (tc, 0, 2) == 0) {
    /* around the last angle whose 16.16 form (plus 180) fits */
    int sign = hegel_draw_bool (tc) ? 1 : -1;
    theta = sign * hegel_draw_int (tc, 32480, 32880);
  } else
    theta = cordic_t_draw_theta (tc, INT_MIN, INT_MAX);

  struct cordic_iq got = cordic_calc_iq (theta);

  double want_i = cordic_t_ref_i (theta);
  double want_q = cordic_t_ref_q (theta);

  HEGEL_ASSERT (fabs ((double) got.i - want_i) <= CORDIC_T_TOL,
                "theta=%d (= %d mod 360): i=%d, but 65536*cos(theta)=%.2f (q=%d, 65536*sin=%.2f)",
                theta, theta % 360, got.i, want_i, got.q, want_q);
  HEGEL_ASSERT (fabs ((double) got.q - want_q) <= CORDIC_T_TOL,
                "theta=%d (= %d mod 360): q=%d, but 65536*sin(theta)=%.2f (i=%d, 65536*cos=%.2f)",
                theta, theta % 360, got.q, want_q, got.i, want_i);
}

int main (void)
{
  hegel_run_test_n (test_iq_any_theta_converted, 2000);
  return 0;
}
