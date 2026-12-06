/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    include/linux/cordic.h  CORDIC_FIXED(), CORDIC_FLOAT(): the
**            16.16 conversions lib/math/cordic.c is written in (cordic.c:58-67)
**            and every caller applies to its result
** Property:  CORDIC_FLOAT (x) is x / 2^16 rounded to the nearest integer,
**            ties away from zero (three runs: any x against llround; the
**            round trip CORDIC_FLOAT (CORDIC_FIXED (n)) == n; the macro
**            given an unparenthesised product or sum, as callers write it)
** Contract:  no kernel-doc on the macros; what the code relies on:
**            cordic.c:63 and :66 compare CORDIC_FLOAT (theta) with +-90 to
**            pick the quadrant, which needs the round trip to be exact for
**            whole degrees; callers turn a 2^16-scaled sample into a DAC
**            value with it (brcmsmac phy_n.c:23066 `CORDIC_FLOAT (q * max_val)`,
**            phy_lcn.c:3370), which needs rounding (truncation would bias
**            the tone toward zero by half a step) and the same result for
**            x and -x up to sign (no DC offset)
** Inputs:    x: any s32 but INT_MIN (the macro negates a negative x, and no
**            caller comes near it); half the cases at m * 2^15 + d,
**            d in -2..2, i.e. on and around every tie and every exact value.
**            n: -32767..32767, the degrees whose 16.16 form fits in s32.
**            Products: s in +-65568 (a cordic_calc_iq component) times a
**            u16 amplitude up to 32000, which stays inside s32
** Would catch: the negative branch rounding differently from the positive
**            one; a tie going toward zero on one side; an operand used
**            without parentheses (`-X` for `-(X)`, `X >> 15` binding inside
**            a sum); CORDIC_FIXED losing the sign through a cast
** Artifact risk: none known.  The model is libm's llround on an exactly
**            representable double (|x| < 2^31, divided by a power of two),
**            not the macro's shifts retyped.  Applying the macro to a value
**            that is not 2^16-scaled is a caller matter and is not tested
**            here (wiki suspect 3). */
#include "common.h"

/* CORDIC_FLOAT (x) against llround (x / 65536). */
static void test_float_rounds_to_nearest (hegel_testcase *tc)
{
  s32 x;

  if (hegel_draw_bool (tc)) {
    int m = hegel_draw_int (tc, -65535, 65535);
    int d = hegel_draw_int (tc, -2, 2);
    x = m * 32768 + d;                /* |x| <= 65535 * 32768 + 2 < INT_MAX */
  } else
    x = hegel_draw_int (tc, -INT_MAX, INT_MAX);

  s32       got  = CORDIC_FLOAT (x);
  long long want = llround ((double) x / 65536.0);

  HEGEL_ASSERT_EQ (got, want, "CORDIC_FLOAT (%d): x / 65536 = %.6f", x, (double) x / 65536.0);
}

/* CORDIC_FIXED (n) is n * 2^16, and CORDIC_FLOAT brings it back. */
static void test_fixed_float_round_trip (hegel_testcase *tc)
{
  int n = hegel_draw_bool (tc) ? hegel_draw_int (tc, -32767, 32767)
                               : hegel_draw_int (tc, -360, 360);

  s32 fixed = CORDIC_FIXED (n);
  HEGEL_ASSERT_EQ (fixed, (long long) n * 65536, "CORDIC_FIXED (%d)", n);

  s32 back = CORDIC_FLOAT (fixed);
  HEGEL_ASSERT_EQ (back, n, "CORDIC_FLOAT (CORDIC_FIXED (%d)), fixed=%d", n, fixed);
}

/* The macro on an expression, the way callers use it. */
static void test_float_of_expression (hegel_testcase *tc)
{
  s32 s       = hegel_draw_int (tc, -65568, 65568);
  u16 max_val = (u16) hegel_draw_int (tc, 0, 32000);

  s32       got_prod  = CORDIC_FLOAT (s * max_val);
  long long want_prod = llround ((double) s * (double) max_val / 65536.0);
  HEGEL_ASSERT_EQ (got_prod, want_prod, "CORDIC_FLOAT (s * max_val), s=%d max_val=%d",
                   s, (int) max_val);

  s32 a = hegel_draw_int (tc, -1073741823, 1073741823);
  s32 b = hegel_draw_int (tc, -1073741823, 1073741823);

  s32       got_sum  = CORDIC_FLOAT (a + b);
  long long want_sum = llround (((double) a + (double) b) / 65536.0);
  HEGEL_ASSERT_EQ (got_sum, want_sum, "CORDIC_FLOAT (a + b), a=%d b=%d", a, b);
}

int main (void)
{
  int rc = 0;

  rc |= hegel_run_test_result_n (test_float_rounds_to_nearest, 3000);
  rc |= hegel_run_test_result_n (test_fixed_float_round_trip, 2000);
  rc |= hegel_run_test_result_n (test_float_of_expression, 2000);
  return rc;
}
