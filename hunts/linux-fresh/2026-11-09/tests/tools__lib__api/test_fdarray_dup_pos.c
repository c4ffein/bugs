/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* fdarray__dup_entry_from (tools/lib/api/fd/array.c) validates its position
** with `if (pos >= from->nr) return -EINVAL;` only: a negative pos reads
** from->entries[pos] and from->priv[pos] before the array.
** Property: for every pos outside [0, from->nr) the call returns -EINVAL and
** leaves the destination unchanged; inside, it appends a copy. */
#include "h24_util.h"
#include "fd/array.c"
#include <poll.h>

static void test_dup_pos (hegel_testcase *tc)
{
  int n = hegel_draw_int (tc, 0, 6);
  int pos = hegel_draw_int (tc, -4, 8);
  struct fdarray *from = fdarray__new (n, 1);
  struct fdarray *to = fdarray__new (0, 2);
  int i, r;
  char note[48];

  HEGEL_ASSERT (from && to, "fdarray__new failed");
  for (i = 0; i < n; i++)
    fdarray__add (from, 50 + i, POLLIN, fdarray_flag__default);
  snprintf (note, sizeof note, "from->nr=%d pos=%d", n, pos);
  hegel_note (tc, note);

  r = fdarray__dup_entry_from (to, pos, from);
  if (pos < 0 || pos >= n) {
    HEGEL_ASSERT (r == -EINVAL, "pos %d (nr %d): returned %d, expected -EINVAL", pos, n, r);
    HEGEL_ASSERT (to->nr == 0, "pos %d: destination grew to %d", pos, to->nr);
  } else {
    HEGEL_ASSERT (r == 0 && to->nr == 1 && to->entries[0].fd == 50 + pos,
                  "pos %d: returned %d, nr %d", pos, r, to->nr);
  }
  fdarray__delete (from);
  fdarray__delete (to);
}

int main (void)
{
  h24_base_init ();
  return h24_run (test_dup_pos, 300);
}
