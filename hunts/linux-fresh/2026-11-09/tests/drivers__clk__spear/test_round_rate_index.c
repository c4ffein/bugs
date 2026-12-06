/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* clk_round_rate_index (drivers/clk/spear/clk.c) against a model.
** For any table of 1..rtbl_cnt rates the returned index is in range and the
** returned rate is calc_rate(index).  For a table in ascending order (what
** every SPEAr table promises: "in ascending order of rates") the result is
** the largest rate <= drate, or the smallest rate when none is <= drate.  For
** any table, the result is <= drate unless it is entry 0. */
#include "spear_fw.h"

#define MAXN 40
static unsigned long tbl[MAXN];

static unsigned long tbl_calc (struct clk_hw *hw, unsigned long prate, int index)
{
  (void) hw; (void) prate;
  if (index < 0 || index >= MAXN) {
    hegel_fail ("calc_rate called with an out-of-range index");
    return 0;
  }
  return tbl[index];
}

static void test_round (hegel_testcase *tc)
{
  int n = hegel_draw_int (tc, 1, MAXN);
  bool ascending = hegel_draw_bool (tc);
  unsigned long r = 0;
  for (int i = 0; i < n; i++) {
    if (ascending) {
      r += (unsigned long) hegel_draw_int (tc, 0, 50000000);
      tbl[i] = r;
    } else {
      tbl[i] = (unsigned long) hegel_draw_i64 (tc, 0, 2000000000);
    }
  }
  unsigned long drate = (unsigned long) hegel_draw_i64 (tc, 0, 2100000000);
  char note[96];
  snprintf (note, sizeof note, "n=%d ascending=%d drate=%lu", n, ascending, drate);
  hegel_note (tc, note);

  int idx = -12345;
  long got = clk_round_rate_index (NULL, drate, 0, tbl_calc, (u8) n, &idx);

  HEGEL_ASSERT (idx >= 0 && idx < n, "index %d out of [0,%d)", idx, n);
  HEGEL_ASSERT ((unsigned long) got == tbl[idx], "returned %ld but table[%d] = %lu",
                got, idx, tbl[idx]);
  HEGEL_ASSERT ((unsigned long) got <= drate || idx == 0,
                "returned %ld > drate %lu at index %d", got, drate, idx);
  if (ascending) {
    unsigned long best = tbl[0];
    for (int i = 0; i < n; i++)
      if (tbl[i] <= drate)
        best = tbl[i];
    HEGEL_ASSERT ((unsigned long) got == best, "ascending table: returned %ld, best %lu",
                  got, best);
  }
}

int main (void)
{
  hegel_run_test_n (test_round, 2000);
  return 0;
}
