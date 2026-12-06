/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* argv_write_select is the pointer-selection in ui_browser__argv_write
** (header.c): the horizontal-scroll offset (browser->priv, advanced by 10 per
** K_RIGHT in list_menu__run) picks str + offset, or a static " " once the
** offset has scrolled past the string.
**
** Property: the returned pointer always points at a valid NUL-terminated
** string wholly inside the entry (or the empty literal) -- never past its
** end.  We dereference every byte of the returned string under ASan, so an
** off-by-one in the `offset >= strlen` guard (e.g. `>`) would read the NUL's
** neighbour or walk off the buffer.  Offsets include the exact-length
** boundary and multiples of 10 (the only values list_menu__run produces),
** plus huge values. */
#include "perf_repro.h"
#include "hegel_c.h"

static void test_select (hegel_testcase *tc)
{
  int len = hegel_draw_int (tc, 0, 64);
  char *str = hegel_alloc (tc, (size_t) len + 1);
  for (int i = 0; i < len; i++)
    str[i] = (char) hegel_draw_int (tc, 1, 255);
  str[len] = 0;
  const char empty[] = " ";

  unsigned long offset;
  switch (hegel_draw_int (tc, 0, 3)) {
  case 0: offset = (unsigned long) hegel_draw_int (tc, 0, 80); break;
  case 1: offset = 10UL * (unsigned long) hegel_draw_int (tc, 0, 12); break;  /* K_RIGHT steps */
  case 2: offset = (unsigned long) len; break;                                 /* boundary */
  default: offset = hegel_draw_u64 (tc, 0, UINT64_MAX); break;
  }

  char note[64];
  snprintf (note, sizeof note, "len=%d offset=%lu", len, offset);
  hegel_note (tc, note);

  const char *r = argv_write_select (str, offset, empty);

  if (offset >= (unsigned long) len) {
    HEGEL_ASSERT (r == empty, "offset %lu >= len %d but did not fall back to empty", offset, len);
  } else {
    HEGEL_ASSERT (r == str + offset, "offset %lu returned wrong pointer", offset);
    HEGEL_ASSERT ((size_t) (r - str) < (size_t) len, "returned pointer past the string");
  }
  /* touch every byte of the result: ASan catches any out-of-bounds pointer */
  size_t sl = strlen (r);
  volatile char sink = 0;
  for (size_t j = 0; j <= sl; j++)
    sink = (char) (sink ^ r[j]);
  (void) sink;
}

int main (void)
{
  hegel_run_test_n (test_select, 1000);
  return 0;
}
