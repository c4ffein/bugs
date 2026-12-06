/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/math/cordic.c  cordic_calc_iq()
** Property:  cordic_calc_iq (theta) and cordic_calc_iq (theta + 360 * k)
**            are the same point, bit for bit
** Contract:  include/linux/cordic.h:51-53 kernel-doc ("The range for theta
**            is for -180 degrees to +180 degrees. Passed values outside this
**            range are converted before doing the actual calculation"): the
**            calculation only ever sees the converted angle, so two angles a
**            whole number of turns apart cannot give different points.
**            Callers rely on it: brcmsmac phy_n.c:23060-23064 and
**            phy_lcn.c:3364-3368 let theta run through tens of turns
** Inputs:    theta and theta + 360 * k both in -32587..32587, where the
**            conversion at cordic.c:58-61 fits in s32 (CORDIC_T_SAFE_MAX);
**            k is drawn from exactly the turns that keep it there, so
**            positive / negative pairs (the two signtheta branches) are
**            common; quarter turns +-1 drawn on purpose
** Would catch: the two signtheta branches folding to different
**            representatives (e.g. -180 vs +180 handled differently by the
**            quadrant step at cordic.c:63-69); an off-by-one in the fold
**            (>= 90 for > 90 on one side only); a remainder taken with the
**            wrong modulus
** Artifact risk: none known.  Exact equality is safe to ask for: both calls
**            run the same integer iteration on the same converted angle (the
**            only angles with two representatives are odd multiples of 180,
**            and both of those reach the iteration as 0 with the sign
**            flipped).  This says nothing about accuracy: test_iq_vs_libm.c
**            does. */
#include "common.h"

static void test_iq_periodic (hegel_testcase *tc)
{
  s32 theta = cordic_t_draw_theta (tc, -CORDIC_T_SAFE_MAX, CORDIC_T_SAFE_MAX);
  /* the whole turns that keep theta + 360 * k inside the range */
  int kmin  = -((theta + CORDIC_T_SAFE_MAX) / 360);
  int kmax  = (CORDIC_T_SAFE_MAX - theta) / 360;
  int k     = hegel_draw_int (tc, kmin, kmax);
  s32 other = theta + 360 * k;

  struct cordic_iq a = cordic_calc_iq (theta);
  struct cordic_iq b = cordic_calc_iq (other);

  HEGEL_ASSERT_EQ (a.i, b.i, "i of theta=%d vs theta%+d turns=%d (q: %d vs %d)",
                   theta, k, other, a.q, b.q);
  HEGEL_ASSERT_EQ (a.q, b.q, "q of theta=%d vs theta%+d turns=%d (i: %d vs %d)",
                   theta, k, other, a.i, b.i);
}

int main (void)
{
  hegel_run_test_n (test_iq_periodic, 3000);
  return 0;
}
