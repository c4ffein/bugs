/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Differential: iio_multiply_value(result, multiplier, type, val, val2) --
** the step that turns raw * consumer-scale into a processed value -- against
** exact 128-bit arithmetic:
**   INT                 m * val
**   INT_PLUS_MICRO/NANO m * sign * (|val| + |val2| / 10^6|9), toward zero
**   FRACTIONAL          m * val / val2, toward zero
**   FRACTIONAL_LOG2     m * val / 2^val2, floored (the kernel's >>, as its
**                       KUnit test pins it)
** Property: return IIO_VAL_INT and *result == the exact value whenever that
** value fits in an int (truncation of out-of-range results is not judged).
**
**   run 1: |multiplier| <= 2^24 (raw * a small consumer scale)  -> green
**   run 2: |multiplier| up to 2^40 (32-bit ADC raw * 1000-ish scale)
**     Suspect: the products multiplier * val (FRACTIONAL_LOG2 with a large
**     val2) and multiplier * abs(val2) are formed in s64 before the shift /
**     division, so they wrap although the final value fits in an int.
**     Expected red for LOG2. */
#include <stdlib.h>
#include "inkern_gen.h"

static void check (hegel_testcase * tc, long long mlim)
{
  static const int types[] = { IIO_VAL_INT, IIO_VAL_INT_PLUS_MICRO, IIO_VAL_INT_PLUS_NANO,
                               IIO_VAL_FRACTIONAL, IIO_VAL_FRACTIONAL_LOG2 };
  int type = types[hegel_draw_int (tc, 0, 4)];
  long long m = hegel_draw_int (tc, 0, 1) ? hegel_draw_i64 (tc, -1000, 1000)
                                          : hegel_draw_i64 (tc, -mlim, mlim);
  int val = hegel_draw_int (tc, 0, 1) ? hegel_draw_int (tc, -5000, 5000)
                                      : hegel_draw_int (tc, INT_MIN + 1, INT_MAX);
  int val2 = 0, result = 0x5a5a5a5a, ret;
  __int128 want;
  char note[128];

  switch (type) {
  case IIO_VAL_INT_PLUS_MICRO: val2 = hegel_draw_int (tc, -999999, 999999); break;
  case IIO_VAL_INT_PLUS_NANO: val2 = hegel_draw_int (tc, -999999999, 999999999); break;
  case IIO_VAL_FRACTIONAL:
    val2 = hegel_draw_int (tc, 0, 1) ? hegel_draw_int (tc, 1, 4096) : hegel_draw_int (tc, 1, INT_MAX);
    if (hegel_draw_bool (tc)) val2 = -val2;
    break;
  case IIO_VAL_FRACTIONAL_LOG2: val2 = hegel_draw_int (tc, 0, 62); break;
  default: break;
  }
  /* INT_PLUS values with a negative integer part keep val2 >= 0 (the
  ** canonical form); val == 0 carries the sign in val2 */
  if ((type == IIO_VAL_INT_PLUS_MICRO || type == IIO_VAL_INT_PLUS_NANO) && val != 0 && val2 < 0)
    val2 = -val2;
  snprintf (note, sizeof note, "type %d m %lld val %d val2 %d", type, m, val, val2);
  hegel_note (tc, note);

  model_multiply (m, type, val, val2, &want);
  ret = iio_multiply_value (&result, m, type, val, val2);
  HEGEL_ASSERT (ret == IIO_VAL_INT, "returned %d", ret);
  if (fits_int (want))
    HEGEL_ASSERT (result == (int)want, "type %d: %lld x (%d, %d) = %d, exact %lld", type, m, val,
                  val2, result, (long long)want);
}

static void test_small (hegel_testcase * tc) { check (tc, 1LL << 24); }
static void test_big (hegel_testcase * tc) { check (tc, 1LL << 40); }

int main (void)
{
  int r = 0;
  r |= hegel_run_test_result_n (test_small, 3000);
  r |= hegel_run_test_result_n (test_big, 3000);
  return r;
}
