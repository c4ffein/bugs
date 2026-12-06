/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shared pieces of the lib/lz4 tests: the kernel API (the real include/linux/lz4.h),
** the assert() record the shim turns lz4_decompress.c's internal asserts into, and a
** generator of compressible data. */
#ifndef LZ4_GEN_H
#define LZ4_GEN_H

#include <stdlib.h>
#include <string.h>
#include "hegel_c.h"
#include <linux/lz4.h>

int lz4_shim_assert_hits;
int lz4_shim_assert_line;

#define LZ4_ASSERTS_CLEAN() \
  HEGEL_ASSERT (lz4_shim_assert_hits == 0, \
                "lz4_decompress.c internal assert failed (first at line %d, %d hits)", \
                lz4_shim_assert_line, lz4_shim_assert_hits)

/* Fill buf with up to max bytes of data shaped to exercise the matcher: literal runs,
** byte runs, and copies of earlier data at drawn distances (including > 64 KB, the
** LZ4 window, when max allows).  Returns the length.  Each piece is a list element. */
static int
gen_data (hegel_testcase *tc, unsigned char *buf, int max)
{
  int big = max > 4096 && HEGEL_DRAW_INT (0, 7) == 0;
  int target = HEGEL_DRAW_INT (0, big ? max : (max < 4096 ? max : 4096));
  int n = 0;
  hegel_start_span (tc, HEGEL_SPAN_LIST);
  while (n < target) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    int room = target - n;
    switch (HEGEL_DRAW_INT (0, 3)) {
    case 0: {                                   /* literals */
      int l = HEGEL_DRAW_INT (1, room < 64 ? room : 64);
      hegel_draw_bytes (tc, l, l, buf + n, l);
      n += l;
      break;
    }
    case 1: {                                   /* run of one byte */
      int l = HEGEL_DRAW_INT (1, room < 300 ? room : 300);
      memset (buf + n, HEGEL_DRAW_INT (0, 255), l);
      n += l;
      break;
    }
    default: {                                  /* back-reference */
      if (n == 0) {
        buf[n++] = (unsigned char) HEGEL_DRAW_INT (0, 255);
        break;
      }
      int far = HEGEL_DRAW_INT (0, 9) == 0;
      int d = far ? HEGEL_DRAW_INT (1, n) : HEGEL_DRAW_INT (1, n < 64 ? n : 64);
      int l = HEGEL_DRAW_INT (1, room < 600 ? room : 600);
      for (int i = 0; i < l; i++, n++)          /* byte-wise: overlapping copies too */
        buf[n] = buf[n - d];
      break;
    }
    }
    hegel_stop_span (tc, 0);
  }
  hegel_stop_span (tc, 0);
  return n;
}

static void
note_sizes (hegel_testcase *tc, const char *what, int a, int b, int c)
{
  char msg[160];
  snprintf (msg, sizeof msg, "%s: %d %d %d", what, a, b, c);
  hegel_note (tc, msg);
}

/* index of the first differing byte, or -1 */
static int
first_diff (const unsigned char *a, const unsigned char *b, int n)
{
  for (int i = 0; i < n; i++)
    if (a[i] != b[i])
      return i;
  return -1;
}

#endif /* LZ4_GEN_H */
