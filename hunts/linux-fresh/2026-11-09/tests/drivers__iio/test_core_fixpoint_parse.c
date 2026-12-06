/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Model: __iio_str_to_fixpoint() (behind iio_str_to_fixpoint() and every
** INT_PLUS_* sysfs write) on well-formed decimal strings
**   [+-]? digits* ( '.' digits* )? ( " dB" | "dB" )? '\n'?
** with at least one digit.  Expected: 0, integer = the integer digits,
** fract = the first d fraction digits (d = digits of fract_mult * 10,
** later digits truncated), and for a negative number the sign on the
** integer part, or on fract when the integer part is 0.
**
**   run 1: up to 9 integer digits (fits in int)          -> green
**   run 2: 10..12 integer digits with a non-zero lead
**     Suspect: the integer part accumulates in an int with no range check
**     ("i = i * 10 + *str - '0'"), so "4294967297.5" parses as 1.5 and
**     returns 0; kstrtoint(), used for IIO_VAL_INT attributes, returns
**     -ERANGE for the same overflow.  Property: success implies the value
**     is the one written.  Expected red. */
#include <stdlib.h>
#include <string.h>
#include "core_gen.h"

static void check (hegel_testcase * tc, int big)
{
  static const int mults[] = { 100000, 100000000, 1000, 1 };
  int mi = hegel_draw_int (tc, 0, 3);
  int fract_mult = mults[mi];
  int d = mi == 0 ? 6 : mi == 1 ? 9 : mi == 2 ? 4 : 1;
  bool scale_db = hegel_draw_bool (tc);
  int sign = hegel_draw_int (tc, 0, 2);
  int ni = big ? hegel_draw_int (tc, 10, 12) : hegel_draw_int (tc, 0, 9);
  int dot = hegel_draw_bool (tc);
  int nf = dot ? hegel_draw_int (tc, 0, 12) : 0;
  int sfx = scale_db ? hegel_draw_int (tc, 0, 2) : 0;
  int nl = hegel_draw_bool (tc);
  char s[64], note[100];
  int o = 0, integer = 12345, fract = 12345, ret;
  long long iv = 0, fv = 0;

  hegel_assume (tc, ni + nf > 0);
  if (sign == 1) s[o++] = '-';
  if (sign == 2) s[o++] = '+';
  for (int k = 0; k < ni; k++) {
    int dg = hegel_draw_int (tc, (big && k == 0) ? 1 : 0, 9);
    s[o++] = '0' + dg;
    iv = iv * 10 + dg;
  }
  if (dot) s[o++] = '.';
  for (int k = 0; k < nf; k++) {
    int dg = hegel_draw_int (tc, 0, 9);
    s[o++] = '0' + dg;
    if (k < d) fv = fv * 10 + dg;
  }
  for (int k = nf; k < d; k++) fv *= 10;
  if (sfx == 1) { memcpy (s + o, " dB", 3); o += 3; }
  if (sfx == 2) { memcpy (s + o, "dB", 2); o += 2; }
  if (nl) s[o++] = '\n';
  s[o] = '\0';
  if (sign == 1) {
    if (iv) iv = -iv; else fv = -fv;
  }
  snprintf (note, sizeof note, "\"%s\" fract_mult %d scale_db %d", s, fract_mult, scale_db);
  hegel_note (tc, note);

  ret = __iio_str_to_fixpoint (s, fract_mult, &integer, &fract, scale_db);
  if (iv >= INT_MIN && iv <= INT_MAX) {
    HEGEL_ASSERT (ret == 0, "well-formed \"%s\" rejected: %d", s, ret);
    HEGEL_ASSERT (integer == iv && fract == fv, "\"%s\" -> (%d, %d), want (%lld, %lld)", s,
                  integer, fract, iv, fv);
  } else {
    HEGEL_ASSERT (ret != 0, "\"%s\" (integer part %lld, out of int range) accepted as (%d, %d)",
                  s, iv, integer, fract);
  }
}

static void test_small (hegel_testcase * tc) { check (tc, 0); }
static void test_big (hegel_testcase * tc) { check (tc, 1); }

int main (void)
{
  int r = 0;
  r |= hegel_run_test_result_n (test_small, 2000);
  r |= hegel_run_test_result_n (test_big, 1000);
  return r;
}
