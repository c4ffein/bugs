/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* fdarray__poll + fdarray__filter on real pipes (tools/lib/api/fd/array.c),
** the way perf uses them: after the writer side of some pipes is closed,
** poll reports POLLHUP on their read ends; filter(POLLERR | POLLHUP) must
** retire exactly the hung, filterable, events != 0 entries (fd -> -1), and
** the comment's promise must hold: a second poll no longer reports them
** (no "poll storm"), while nonfilterable entries keep their fd and events.
** Model: per pipe, readable = data written, hung = writer closed. */
#include "h24_util.h"
#include "fd/array.c"
#include <poll.h>

#define MAXP 16

static void test_poll_filter (hegel_testcase *tc)
{
  int n = hegel_draw_int (tc, 1, MAXP);
  int rd[MAXP], wr[MAXP], hung[MAXP], data[MAXP], ev[MAXP];
  unsigned fl[MAXP];
  int init_alloc = hegel_draw_int (tc, 0, 4);
  int autogrow = hegel_draw_int (tc, 1, 4);
  struct fdarray *fda = fdarray__new (init_alloc, autogrow);
  int i, r, exp, exp_left;
  char note[64];

  HEGEL_ASSERT (fda != NULL, "fdarray__new failed");
  for (i = 0; i < n; i++) {
    int p[2];
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    if (pipe (p)) { hegel_health_fail ("pipe"); return; }
    rd[i] = p[0];
    wr[i] = p[1];
    data[i] = hegel_draw_bool (tc);
    hung[i] = hegel_draw_bool (tc);
    ev[i] = hegel_draw_int (tc, 0, 3) ? POLLIN : 0;
    fl[i] = (unsigned) hegel_draw_int (tc, 0, 1) ? fdarray_flag__nonfilterable : 0;
    if (data[i] && write (wr[i], "x", 1) != 1) { hegel_health_fail ("write"); return; }
    if (hung[i]) { close (wr[i]); wr[i] = -1; }
    r = fdarray__add (fda, rd[i], (short) ev[i], (enum fdarray_flags) fl[i]);
    HEGEL_ASSERT (r == i, "add returned %d, expected %d", r, i);
    hegel_stop_span (tc, 0);
  }
  snprintf (note, sizeof note, "n=%d", n);
  hegel_note (tc, note);

  /* poll counts entries with any revents: POLLIN if requested and data,
  ** POLLHUP whenever the writer is gone (reported even with events == 0). */
  exp = 0;
  for (i = 0; i < n; i++)
    if (hung[i] || (data[i] && ev[i]))
      exp++;
  r = fdarray__poll (fda, 0);
  HEGEL_ASSERT (r == exp, "first poll returned %d, model %d", r, exp);
  for (i = 0; i < n; i++)
    HEGEL_ASSERT (!!(fda->entries[i].revents & POLLHUP) == hung[i],
                  "entry %d: POLLHUP %d but hung %d", i,
                  !!(fda->entries[i].revents & POLLHUP), hung[i]);

  exp_left = 0;
  for (i = 0; i < n; i++)
    if (!fl[i] && ev[i] && !hung[i])
      exp_left++;
  r = fdarray__filter (fda, POLLERR | POLLHUP, NULL, NULL);
  HEGEL_ASSERT (r == exp_left, "filter returned %d, model %d", r, exp_left);

  for (i = 0; i < n; i++) {
    int retired = !fl[i] && ev[i] && hung[i];
    HEGEL_ASSERT (fda->entries[i].fd == (retired ? -1 : rd[i]),
                  "entry %d: fd %d after filter (retired=%d)", i, fda->entries[i].fd, retired);
    HEGEL_ASSERT (fda->entries[i].events == (retired ? 0 : ev[i]),
                  "entry %d: events %d after filter", i, fda->entries[i].events);
  }

  /* Second poll: retired entries are ignored by poll (fd -1). */
  exp = 0;
  for (i = 0; i < n; i++) {
    int retired = !fl[i] && ev[i] && hung[i];
    if (!retired && (hung[i] || (data[i] && ev[i])))
      exp++;
  }
  r = fdarray__poll (fda, 0);
  HEGEL_ASSERT (r == exp, "second poll returned %d, model %d", r, exp);

  for (i = 0; i < n; i++) {
    close (rd[i]);
    if (wr[i] >= 0)
      close (wr[i]);
  }
  fdarray__delete (fda);
}

int main (void)
{
  h24_base_init ();
  return h24_run (test_poll_filter, 500);
}
