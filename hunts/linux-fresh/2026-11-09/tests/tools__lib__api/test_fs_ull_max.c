/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* filename__read_ull / _xll (tools/lib/api/fs/fs.c) use `*value !=
** ULLONG_MAX` as their only success test.  That conflates three inputs:
** the valid value 2^64-1 (e.g. an all-ones u64 attribute) is reported as an
** error, while an overflowing number (strtoull clamps it to ULLONG_MAX) is
** correctly an error, and a negative number like "-1" (strtoull negates:
** ULLONG_MAX) is an error but "-2" silently reads as 2^64-2.
** Property: the outcome follows the text, not the clamp value:
**   "18446744073709551615" / "0xffffffffffffffff" -> err 0, value 2^64-1;
**   a number with more digits than fit            -> err != 0;
**   "-<n>" for n >= 1                              -> err != 0 (not a u64). */
#include "h24_util.h"
#include "fs/fs.c"

static void test_ull_max (hegel_testcase *tc)
{
  int kind = hegel_draw_int (tc, 0, 2);
  char path[128], text[96];
  unsigned long long got = 0;
  int err, xll = hegel_draw_bool (tc), tl;

  if (kind == 0) {
    tl = snprintf (text, sizeof text, xll ? "ffffffffffffffff\n" : "18446744073709551615\n");
  } else if (kind == 1) {
    int extra = hegel_draw_int (tc, 1, 10);
    tl = snprintf (text, sizeof text, xll ? "1ffffffffffffffff" : "18446744073709551616");
    while (extra-- > 1 && tl < 60)
      text[tl++] = '7';
    text[tl] = '\0';
  } else {
    unsigned long long n = hegel_draw_u64 (tc, 1, 1000000);
    tl = snprintf (text, sizeof text, xll ? "-%llx" : "-%llu", n);
  }
  h24_path (path, sizeof path, "ullmax");
  h24_write_file (path, text, (size_t) tl);
  hegel_note (tc, text);

  err = xll ? filename__read_xll (path, &got) : filename__read_ull (path, &got);
  if (kind == 0) {
    HEGEL_ASSERT (err == 0 && got == ULLONG_MAX,
                  "valid 2^64-1 ('%s'): err %d value %llu", text, err, got);
  } else {
    HEGEL_ASSERT (err != 0, "'%s' is not a u64 but read as %llu with err 0", text, got);
  }
}

int main (void)
{
  h24_base_init ();
  return h24_run (test_ull_max, 300);
}
