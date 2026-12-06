/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/math/cordic.c  cordic_calc_iq(), composed with
**            CORDIC_FLOAT() the way the brcmsmac callers turn its result
**            into a transmit sample
** Property:  CORDIC_FLOAT (cordic_calc_iq (theta).i * max_val) is within
**            0.5 + 32 * max_val / 65536 of max_val * cos (theta), and the
**            same for q and sin: the sample is the ideal one rounded, never
**            more than one step from it, and so never larger than max_val
** Contract:  callers brcmsmac phy_n.c:23062-23067 (`tone_buf[t].q =
**            (s32)CORDIC_FLOAT(tone_buf[t].q * max_val)`) and
**            phy_lcn.c:3366-3371, which packs the two samples into 10-bit
**            fields (`& 0x3ff`): a sample above max_val would wrap into the
**            sign bit there when max_val is the field's maximum.  The
**            scaling is cordic.h:50-51 ("scaled by 2^16")
** Inputs:    theta: -16000..16000 degrees (callers start at 0 and add a
**            fixed rotation per sample, up to 15042 in tree; the LCN-PHY
**            caller takes a signed frequency, so negative rotations too);
**            max_val: 0..511 (what a signed 10-bit sample can hold; in-tree
**            amplitudes are 0, 20, 40, 88, 181 and a caller-supplied u16),
**            half the cases at 511 or one of those
** Would catch: CORDIC_FLOAT truncating where it should round (error up to
**            a whole step, most visible at small amplitudes); a sign error
**            in one quadrant; a component far enough above 2^16 near an
**            axis to make the sample overshoot max_val; the product
**            leaving s32
** Artifact risk: the bound uses the hand-derived tolerance of common.h (at
**            max_val = 511 it is 0.75 of a step).  It is never stricter
**            than test_iq_vs_libm.c on the components themselves: it can
**            fail only where a component is more than 32 units off, or
**            where the rounding or the product is wrong.  This is the
**            end-to-end form of that test plus test_fixed_float_macros.c,
**            so a failure here alone points at their composition. */
#include "common.h"

static const int tree_amplitudes[] = { 0, 20, 40, 88, 181, 511 };

static void test_tone_sample_scaled (hegel_testcase *tc)
{
  s32 theta = cordic_t_draw_theta (tc, -CORDIC_T_CALLER_MAX, CORDIC_T_CALLER_MAX);
  u16 max_val;

  if (hegel_draw_bool (tc))
    max_val = (u16) tree_amplitudes[hegel_draw_int (tc, 0, 5)];
  else
    max_val = (u16) hegel_draw_int (tc, 0, 511);

  struct cordic_iq tone = cordic_calc_iq (theta);

  s32 i_samp = CORDIC_FLOAT (tone.i * max_val);
  s32 q_samp = CORDIC_FLOAT (tone.q * max_val);

  double want_i = cordic_t_ref_i (theta) * max_val / 65536.0;
  double want_q = cordic_t_ref_q (theta) * max_val / 65536.0;
  double bound  = 0.5 + (double) CORDIC_T_TOL * max_val / 65536.0 + 1e-9;

  HEGEL_ASSERT (fabs ((double) i_samp - want_i) <= bound,
                "theta=%d max_val=%d: i sample %d, but max_val*cos(theta)=%.4f (i=%d)",
                theta, (int) max_val, i_samp, want_i, tone.i);
  HEGEL_ASSERT (fabs ((double) q_samp - want_q) <= bound,
                "theta=%d max_val=%d: q sample %d, but max_val*sin(theta)=%.4f (q=%d)",
                theta, (int) max_val, q_samp, want_q, tone.q);

  /* what the 10-bit field needs: follows from the two above, stated on its own */
  HEGEL_ASSERT (abs (i_samp) <= max_val && abs (q_samp) <= max_val,
                "theta=%d max_val=%d: sample (%d, %d) exceeds the amplitude",
                theta, (int) max_val, i_samp, q_samp);
}

int main (void)
{
  hegel_run_test_n (test_tone_sample_scaled, 3000);
  return 0;
}
