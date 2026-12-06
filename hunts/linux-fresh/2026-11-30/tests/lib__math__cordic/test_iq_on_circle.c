/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/math/cordic.c  cordic_calc_iq()
** Property:  for every s32 theta the returned point lies on the circle of
**            radius 2^16: 65504^2 <= i^2 + q^2 <= 65568^2 (2^16 +- 32), and
**            the call itself trips neither sanitizer
** Contract:  include/linux/cordic.h:49-51 kernel-doc (i and q are a cosine
**            and a sine "scaled by 2^16"): whatever angle the function
**            settles on, a (cos, sin) pair has unit length.  Callers depend
**            on the bound, not only on the angle: they multiply each
**            component by a u16 amplitude in s32 (brcmsmac phy_n.c:23066-23067,
**            phy_lcn.c:3370-3371; b43 phy_n.c:1563-1564), which is only in
**            range while |i|, |q| stay about 2^16
** Inputs:    theta: any s32 (quarter turns +-1, INT_MIN / INT_MAX and their
**            neighbours drawn on purpose).  Unlike the accuracy tests this
**            one has no domain restriction: past 32587 degrees the angle is
**            wrong (test_iq_any_theta_converted.c) but every iteration is
**            still a rotation by +-arctan (2^-k) from (39797, 0)
** Would catch: an intermediate overflow in the rotation for an angle the
**            fold leaves outside -90..90; CORDIC_ANGLE_GEN not matching
**            CORDIC_NUM_ITER (the gain is only cancelled for 18 iterations);
**            a `>>` applied to the wrong component (the step would no longer
**            be a rotation and the length would drift); a shift count
**            reaching 32 if the iteration count grew (UBSan)
** Artifact risk: the +-32 band is the hand-derived bound of common.h (the
**            length error is under 25.2), not a measured one.  With -fwrapv
**            UBSan does not check signed `<<` for overflow or a negative
**            left operand, so CORDIC_FIXED (theta) at cordic.c:58 is not
**            reported; if a compiler does report it, that is this build's
**            dialect and not a finding. */
#include "common.h"

#define RADIUS_LO (65536 - CORDIC_T_TOL)
#define RADIUS_HI (65536 + CORDIC_T_TOL)

static void test_iq_on_circle (hegel_testcase *tc)
{
  s32 theta = cordic_t_draw_theta (tc, INT_MIN, INT_MAX);

  struct cordic_iq got = cordic_calc_iq (theta);

  int64_t len2 = (int64_t) got.i * got.i + (int64_t) got.q * got.q;

  HEGEL_ASSERT (len2 >= (int64_t) RADIUS_LO * RADIUS_LO
                && len2 <= (int64_t) RADIUS_HI * RADIUS_HI,
                "theta=%d: (i, q) = (%d, %d) has length %.2f, not 65536 +- %d",
                theta, got.i, got.q, sqrt ((double) len2), CORDIC_T_TOL);
}

int main (void)
{
  hegel_run_test_n (test_iq_on_circle, 3000);
  return 0;
}
