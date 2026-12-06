/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* struct fdarray (tools/lib/api/fd/array.c) against a plain-array model.
** A random sequence of add / dup_entry_from (from another array and from
** itself) / grow / simulated poll results (revents) / priv writes / filter /
** fprintf, with nr_autogrow >= 1.  After every operation:
**  - nr, available entries (nr_alloc - nr) and every entry's fd / events /
**    revents / priv.flags / priv.idx match the model;
**  - filter returns the number of filterable entries still active, calls the
**    destructor exactly for the entries whose revents matched (in index
**    order), and turns those into fd -1 / events 0 / revents 0, leaving
**    nonfilterable ones untouched;
**  - fprintf prints "<nr> [ fd0, fd1 ]" and returns the byte count. */
#include "h24_util.h"
#include "fd/array.c"
#include <poll.h>

#define MAXE 256

struct ment { int fd; short events, revents; unsigned flags; int idx; };
struct model { int nr, nr_alloc; struct ment e[MAXE]; };

static int destroyed[MAXE], n_destroyed;

static void destructor (struct fdarray *fda, int pos, void *arg)
{
  (void) fda;
  HEGEL_ASSERT (arg == (void *) destroyed, "destructor got wrong arg");
  if (n_destroyed < MAXE)
    destroyed[n_destroyed++] = pos;
}

static void check (hegel_testcase *tc, struct fdarray *fda, struct model *m, const char *op)
{
  HEGEL_ASSERT (fda->nr == m->nr, "after %s: nr %d, model %d", op, fda->nr, m->nr);
  HEGEL_ASSERT (fda->nr_alloc == m->nr_alloc, "after %s: nr_alloc %d, model %d", op,
                fda->nr_alloc, m->nr_alloc);
  HEGEL_ASSERT (fdarray__available_entries (fda) == m->nr_alloc - m->nr,
                "after %s: available %d", op, fdarray__available_entries (fda));
  for (int i = 0; i < m->nr; i++) {
    HEGEL_ASSERT (fda->entries[i].fd == m->e[i].fd, "after %s: [%d].fd %d, model %d", op, i,
                  fda->entries[i].fd, m->e[i].fd);
    HEGEL_ASSERT (fda->entries[i].events == m->e[i].events, "after %s: [%d].events %d, model %d",
                  op, i, fda->entries[i].events, m->e[i].events);
    HEGEL_ASSERT (fda->entries[i].revents == m->e[i].revents,
                  "after %s: [%d].revents %d, model %d", op, i, fda->entries[i].revents,
                  m->e[i].revents);
    HEGEL_ASSERT (fda->priv[i].flags == m->e[i].flags, "after %s: [%d].flags %u, model %u", op,
                  i, fda->priv[i].flags, m->e[i].flags);
    HEGEL_ASSERT (fda->priv[i].idx == m->e[i].idx, "after %s: [%d].idx %d, model %d", op, i,
                  fda->priv[i].idx, m->e[i].idx);
  }
}

/* Model of fdarray__add; returns the position or -1 when the model is full. */
static int model_add (struct model *m, int autogrow, int fd, short ev, unsigned flags, int idx)
{
  if (m->nr == m->nr_alloc)
    m->nr_alloc += autogrow;
  m->e[m->nr] = (struct ment) { fd, ev, 0, flags, idx };
  return m->nr++;
}

static void test_fdarray_model (hegel_testcase *tc)
{
  int nr_alloc = hegel_draw_int (tc, 0, 8);
  int autogrow = hegel_draw_int (tc, 1, 8);
  int other_n = hegel_draw_int (tc, 0, 6);
  int n_ops = hegel_draw_int (tc, 0, 40);
  struct model *m = hegel_alloc (tc, sizeof *m);
  struct fdarray *fda = fdarray__new (nr_alloc, autogrow);
  struct fdarray other;
  int i, op;

  HEGEL_ASSERT (fda != NULL, "fdarray__new(%d, %d) failed", nr_alloc, autogrow);
  m->nr = 0;
  m->nr_alloc = nr_alloc;
  HEGEL_ASSERT (fda->nr_autogrow == autogrow, "nr_autogrow %d", fda->nr_autogrow);
  check (tc, fda, m, "new");

  /* A source array for dup_entry_from, built with init + add. */
  fdarray__init (&other, 2);
  for (i = 0; i < other_n; i++) {
    int pos = fdarray__add (&other, 100 + i, (short) (POLLIN | (i & 1 ? POLLOUT : 0)),
                            (enum fdarray_flags) (i % 4));
    HEGEL_ASSERT (pos == i, "other: add returned %d, expected %d", pos, i);
    other.priv[i].idx = 1000 + i;
  }

  for (op = 0; op < n_ops; op++) {
    int kind = hegel_draw_int (tc, 0, 7);
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    switch (kind) {
    case 0: case 1: { /* add */
      int fd = hegel_draw_int (tc, -1, 1000);
      short ev = (short) hegel_draw_int (tc, 0, 0x3f);
      unsigned flags = (unsigned) hegel_draw_int (tc, 0, 3);
      int pos;
      if (m->nr >= MAXE - 1) break;
      pos = fdarray__add (fda, fd, ev, (enum fdarray_flags) flags);
      /* add leaves priv.idx as it was in the slot: zero for a fresh slot */
      HEGEL_ASSERT (pos == model_add (m, autogrow, fd, ev, flags, 0),
                    "add returned %d, model %d", pos, m->nr - 1);
      check (tc, fda, m, "add");
      break;
    }
    case 2: { /* dup_entry_from other (pos may be out of range: -EINVAL) */
      int pos = hegel_draw_int (tc, 0, other_n + 1);
      int r;
      if (m->nr >= MAXE - 1) break;
      r = fdarray__dup_entry_from (fda, pos, &other);
      if (pos >= other_n) {
        HEGEL_ASSERT (r == -EINVAL, "dup pos %d >= nr %d returned %d", pos, other_n, r);
      } else {
        int mp = model_add (m, autogrow, other.entries[pos].fd, other.entries[pos].events,
                            other.priv[pos].flags, other.priv[pos].idx);
        HEGEL_ASSERT (r == mp, "dup returned %d, model %d", r, mp);
      }
      check (tc, fda, m, "dup_entry_from");
      break;
    }
    case 3: { /* self dup (exercises realloc of the source while copying) */
      int pos, r, mp;
      struct ment src;
      if (m->nr == 0 || m->nr >= MAXE - 1) break;
      pos = hegel_draw_int (tc, 0, m->nr - 1);
      src = m->e[pos];
      r = fdarray__dup_entry_from (fda, pos, fda);
      mp = model_add (m, autogrow, src.fd, src.events, src.flags, src.idx);
      HEGEL_ASSERT (r == mp, "self dup returned %d, model %d", r, mp);
      check (tc, fda, m, "self dup");
      break;
    }
    case 4: { /* grow */
      int extra = hegel_draw_int (tc, 0, 5);
      int r;
      if (m->nr_alloc + extra >= MAXE) break;
      r = fdarray__grow (fda, extra);
      HEGEL_ASSERT (r == 0, "grow(%d) returned %d", extra, r);
      m->nr_alloc += extra;
      check (tc, fda, m, "grow");
      break;
    }
    case 5: { /* a poll result / priv write on one entry */
      int pos;
      if (m->nr == 0) break;
      pos = hegel_draw_int (tc, 0, m->nr - 1);
      m->e[pos].revents = (short) hegel_draw_int (tc, 0, 0x3f);
      m->e[pos].idx = hegel_draw_int (tc, -5, 5000);
      fda->entries[pos].revents = m->e[pos].revents;
      fda->priv[pos].idx = m->e[pos].idx;
      check (tc, fda, m, "set revents");
      break;
    }
    case 6: { /* filter */
      short mask = (short) hegel_draw_int (tc, 0, 0x3f);
      int use_d = hegel_draw_bool (tc);
      int exp_nr = 0, exp_d[MAXE], n_exp_d = 0, r;
      for (i = 0; i < m->nr; i++) {
        struct ment *x = &m->e[i];
        if (x->flags & fdarray_flag__nonfilterable) continue;
        if (!x->events) continue;
        if (x->revents & mask) {
          exp_d[n_exp_d++] = i;
          x->fd = -1;
          x->events = x->revents = 0;
          continue;
        }
        exp_nr++;
      }
      n_destroyed = 0;
      r = fdarray__filter (fda, mask, use_d ? destructor : NULL, destroyed);
      HEGEL_ASSERT (r == exp_nr, "filter(0x%x) returned %d, model %d", mask, r, exp_nr);
      if (use_d) {
        HEGEL_ASSERT (n_destroyed == n_exp_d, "destructor called %d times, model %d",
                      n_destroyed, n_exp_d);
        for (i = 0; i < n_exp_d; i++)
          HEGEL_ASSERT (destroyed[i] == exp_d[i], "destructor call %d on %d, model %d", i,
                        destroyed[i], exp_d[i]);
      }
      check (tc, fda, m, "filter");
      break;
    }
    case 7: { /* fprintf */
      char *s = NULL, exp[MAXE * 8 + 32];
      size_t sl = 0;
      int el = 0, r;
      FILE *fp = open_memstream (&s, &sl);
      if (!fp) { hegel_health_fail ("open_memstream"); return; }
      r = fdarray__fprintf (fda, fp);
      fclose (fp);
      el += sprintf (exp + el, "%d [ ", m->nr);
      for (i = 0; i < m->nr; i++)
        el += sprintf (exp + el, "%s%d", i ? ", " : "", m->e[i].fd);
      el += sprintf (exp + el, " ]");
      HEGEL_ASSERT (r == el, "fprintf returned %d, wrote/expected %d", r, el);
      HEGEL_ASSERT (sl == (size_t) el && memcmp (s, exp, (size_t) el) == 0,
                    "fprintf wrote '%.60s', expected '%.60s'", s, exp);
      free (s);
      break;
    }
    }
    hegel_stop_span (tc, 0);
  }
  fdarray__exit (&other);
  fdarray__delete (fda);
}

int main (void)
{
  h24_base_init ();
  return h24_run (test_fdarray_model, 1000);
}
