/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* fdarray__add (tools/lib/api/fd/array.c) when the array is full and
** nr_autogrow is 0: fdarray__grow(fda, 0) "succeeds" without adding room and
** fdarray__add then stores entries[nr] / priv[nr] past the allocation.
** nr_autogrow == 0 is reachable through the public API: fdarray__new(n, 0),
** fdarray__init(fda, 0), and fdarray__exit() itself re-inits with 0, so an
** exited array reused with fdarray__add hits it.
** Property: fdarray__add either returns a position < nr_alloc (and the entry
** reads back) or a negative error; it never writes outside the arrays
** (ASan heap-buffer-overflow otherwise). */
#include "h24_util.h"
#include "fd/array.c"
#include <poll.h>

static void test_autogrow_zero (hegel_testcase *tc)
{
  int how = hegel_draw_int (tc, 0, 2); /* 0: new(n,0)  1: init(0)  2: used then exit */
  int n = hegel_draw_int (tc, 0, 4);
  int adds = hegel_draw_int (tc, 1, 8);
  struct fdarray local, *fda;
  int i, r;
  char note[64];

  snprintf (note, sizeof note, "how=%d n=%d adds=%d", how, n, adds);
  hegel_note (tc, note);
  if (how == 0) {
    fda = fdarray__new (n, 0);
    HEGEL_ASSERT (fda != NULL, "fdarray__new(%d, 0) failed", n);
  } else {
    fda = &local;
    fdarray__init (fda, how == 1 ? 0 : 4);
    if (how == 2) {
      for (i = 0; i < n; i++)
        fdarray__add (fda, i, POLLIN, fdarray_flag__default);
      fdarray__exit (fda); /* leaves nr_autogrow == 0 */
    }
  }
  for (i = 0; i < adds; i++) {
    r = fdarray__add (fda, 10 + i, POLLIN, fdarray_flag__default);
    if (r < 0)
      break;
    HEGEL_ASSERT (r < fda->nr_alloc, "add %d returned pos %d but nr_alloc is %d", i, r,
                  fda->nr_alloc);
    HEGEL_ASSERT (fda->entries[r].fd == 10 + i, "entry %d does not read back", r);
  }
  if (how == 0)
    fdarray__delete (fda);
  else
    fdarray__exit (fda);
}

int main (void)
{
  h24_base_init ();
  return h24_run (test_autogrow_zero, 200);
}
