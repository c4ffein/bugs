/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (model / differential, cvs_checksum): the additive dword checksum
**   - returns 0 and warns once when len is not a multiple of 4 (its guard);
**   - over a multiple-of-4 buffer equals the 32-bit-wrapping sum of its
**     dwords, computed here independently (a u64 accumulator truncated),
**     so overflow wraps exactly as the hardware expects;
**   - is order-independent (a permuted buffer has the same checksum);
**   - is additive over concatenation: checksum(a ++ b) == checksum(a) +
**     checksum(b) (mod 2^32). */
#include <stdlib.h>
#include "cvs_harness.h"

#define MAXW 32

static void test_checksum (hegel_testcase *tc)
{
  u32 words[MAXW];
  int n = hegel_draw_int (tc, 0, MAXW);
  int mode = hegel_draw_int (tc, 0, 3);
  int i;

  for (i = 0; i < n; i++)
    words[i] = (u32) hegel_draw_i64 (tc, 0, 0xFFFFFFFFLL);

  if (mode == 0) {
    /* non-multiple-of-4 length: must warn and return 0 */
    int extra = hegel_draw_int (tc, 1, 3);
    size_t len = (size_t) n * 4 + extra;
    u32 r;
    kcvs_warns = 0;
    r = cvs_checksum (words, len);
    HEGEL_ASSERT (r == 0, "checksum of a non-dword length returned 0x%x, not 0", r);
    HEGEL_ASSERT (kcvs_warns == 1, "WARN_ON_ONCE did not fire for len %% 4 != 0 (warns=%d)",
                  kcvs_warns);
    return;
  }

  /* reference: 32-bit-wrapping sum of the dwords */
  {
    u64 acc = 0;
    u32 got;
    for (i = 0; i < n; i++)
      acc += words[i];
    kcvs_warns = 0;
    got = cvs_checksum (words, (size_t) n * 4);
    HEGEL_ASSERT (kcvs_warns == 0, "WARN fired for a valid length");
    HEGEL_ASSERT (got == (u32) acc, "checksum 0x%x, reference 0x%x (n=%d)", got, (u32) acc, n);
  }

  if (mode == 2 && n >= 2) {
    /* order independence: swap two drawn positions */
    u32 copy[MAXW];
    int a = hegel_draw_int (tc, 0, n - 1), b = hegel_draw_int (tc, 0, n - 1);
    u32 t;
    memcpy (copy, words, (size_t) n * 4);
    t = copy[a]; copy[a] = copy[b]; copy[b] = t;
    HEGEL_ASSERT (cvs_checksum (copy, (size_t) n * 4) == cvs_checksum (words, (size_t) n * 4),
                  "checksum changed when two dwords were swapped");
  }

  if (mode == 3) {
    /* additive over a split at a drawn boundary */
    int k = hegel_draw_int (tc, 0, n);
    u32 whole = cvs_checksum (words, (size_t) n * 4);
    u32 lo = cvs_checksum (words, (size_t) k * 4);
    u32 hi = cvs_checksum (words + k, (size_t) (n - k) * 4);
    HEGEL_ASSERT (whole == (u32) (lo + hi),
                  "checksum not additive at split %d: 0x%x vs 0x%x+0x%x", k, whole, lo, hi);
  }
}

int main (void)
{
  cvs_run (test_checksum, 2000);
  return 0;
}
