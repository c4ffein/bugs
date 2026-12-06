/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rust/helpers/list.c (rust_helper_INIT_LIST_HEAD, rust_helper_list_add_tail)
** and the rest of include/linux/list.h, built with CONFIG_LIST_HARDENED and
** CONFIG_DEBUG_LIST so every add / del runs lib/list_debug.c's corruption
** checks.  Two lists A and B are driven by a random operation sequence and
** compared with array models after every step: forward and backward walks,
** list_empty / list_empty_careful / list_is_singular / list_count_nodes /
** list_first_entry_or_null / list_last_entry_or_null / list_is_first /
** list_is_last.  A corruption report (WARN) on any of these valid sequences
** fails the test.  Operations: add, add_tail (the helper), del, del_init,
** move, move_tail, replace, swap, rotate_left, rotate_to_front,
** bulk_move_tail, cut_position and cut_before (into a scratch list, spliced
** on into B), splice / splice_tail (+ re-init), splice_init /
** splice_tail_init.  A second property does the same for hlist. */
#define CONFIG_LIST_HARDENED 1
#define CONFIG_DEBUG_LIST 1
#include "hegel_c.h"

#define __rust_helper
#include "rust/helpers/list.c"
#include "lib/list_debug.c"

#define NITEMS 48

struct item {
  struct list_head  l;
  struct hlist_node h;
  int               id;
  int               where;   /* 0 free, 1 A, 2 B */
};

typedef struct { int v[NITEMS]; int n; } lmodel;

static int
lm_index (const lmodel * m, int id)
{
  for (int i = 0; i < m->n; i++)
    if (m->v[i] == id)
      return i;
  return -1;
}

static void
lm_insert (lmodel * m, int at, int id)
{
  memmove (&m->v[at + 1], &m->v[at], (size_t) (m->n - at) * sizeof (int));
  m->v[at] = id;
  m->n++;
}

static void
lm_remove (lmodel * m, int at)
{
  memmove (&m->v[at], &m->v[at + 1], (size_t) (m->n - at - 1) * sizeof (int));
  m->n--;
}

static struct item items[NITEMS];

static void
check_list (const char * name, struct list_head * head, const lmodel * m, int where)
{
  int i = 0;
  struct list_head * p;
  struct list_head * prev = head;
  list_for_each (p, head) {
    HEGEL_ASSERT (i < m->n, "list %s: longer than the model (%d)", name, m->n);
    struct item * it = list_entry (p, struct item, l);
    HEGEL_ASSERT (it->id == m->v[i], "list %s position %d: item %d, want %d", name, i,
                  it->id, m->v[i]);
    HEGEL_ASSERT (p->prev == prev, "list %s position %d: bad prev link", name, i);
    HEGEL_ASSERT (it->where == where, "list %s: item %d thinks it is elsewhere", name, it->id);
    HEGEL_ASSERT (list_is_first (p, head) == (i == 0), "list %s: list_is_first wrong at %d", name, i);
    HEGEL_ASSERT (list_is_last (p, head) == (i == m->n - 1), "list %s: list_is_last wrong at %d",
                  name, i);
    prev = p;
    i++;
  }
  HEGEL_ASSERT (i == m->n, "list %s: %d entries, model %d", name, i, m->n);
  HEGEL_ASSERT (head->prev == prev, "list %s: head->prev is not the last entry", name);
  i = m->n - 1;
  list_for_each_prev (p, head) {
    HEGEL_ASSERT (i >= 0 && list_entry (p, struct item, l)->id == m->v[i],
                  "list %s: reverse walk wrong at %d", name, i);
    i--;
  }
  HEGEL_ASSERT (list_empty (head) == (m->n == 0), "list %s: list_empty wrong", name);
  HEGEL_ASSERT (list_empty_careful (head) == (m->n == 0), "list %s: list_empty_careful wrong", name);
  HEGEL_ASSERT (list_is_singular (head) == (m->n == 1), "list %s: list_is_singular wrong", name);
  HEGEL_ASSERT (list_count_nodes (head) == (size_t) m->n, "list %s: list_count_nodes wrong", name);
  struct item * f = list_first_entry_or_null (head, struct item, l);
  struct item * la = list_last_entry_or_null (head, struct item, l);
  HEGEL_ASSERT (m->n ? (f && f->id == m->v[0]) : f == NULL, "list %s: first_entry_or_null", name);
  HEGEL_ASSERT (m->n ? (la && la->id == m->v[m->n - 1]) : la == NULL,
                "list %s: last_entry_or_null", name);
}

static int
pick_free (hegel_testcase * tc)
{
  int start = hegel_draw_int (tc, 0, NITEMS - 1);
  for (int k = 0; k < NITEMS; k++) {
    int id = (start + k) % NITEMS;
    if (items[id].where == 0)
      return id;
  }
  return -1;
}

enum {
  OP_ADD, OP_ADD_TAIL, OP_DEL, OP_DEL_INIT, OP_MOVE, OP_MOVE_TAIL, OP_REPLACE, OP_SWAP,
  OP_ROTATE_LEFT, OP_ROTATE_TO_FRONT, OP_BULK_MOVE_TAIL, OP_CUT_POSITION, OP_CUT_BEFORE,
  OP_SPLICE, OP_SPLICE_INIT, OP_N
};
static const char * const op_name[OP_N] = {
  "add", "add_tail", "del", "del_init", "move", "move_tail", "replace", "swap",
  "rotate_left", "rotate_to_front", "bulk_move_tail", "cut_position", "cut_before",
  "splice", "splice_init",
};

static void
test_list_model (hegel_testcase * tc)
{
  struct list_head A, B, C;
  lmodel ma = { .n = 0 }, mb = { .n = 0 };
  memset (items, 0, sizeof items);
  for (int i = 0; i < NITEMS; i++)
    items[i].id = i;
  rust_helper_INIT_LIST_HEAD (&A);
  rust_helper_INIT_LIST_HEAD (&B);

  int n_ops = hegel_draw_int (tc, 1, 80);
  for (int step = 0; step < n_ops; step++) {
    int op = hegel_draw_int (tc, 0, OP_N - 1);
    int which = hegel_draw_int (tc, 1, 2);            /* the list the op is about */
    struct list_head * H = which == 1 ? &A : &B, * O = which == 1 ? &B : &A;
    lmodel * mh = which == 1 ? &ma : &mb, * mo = which == 1 ? &mb : &ma;
    int other = 3 - which;
    char note[96];
    snprintf (note, sizeof note, "step %d: %s on %c (A %d, B %d)", step, op_name[op],
              which == 1 ? 'A' : 'B', ma.n, mb.n);
    hegel_note (tc, note);

    switch (op) {
    case OP_ADD:
    case OP_ADD_TAIL: {
      int id = pick_free (tc);
      if (id < 0)
        break;
      if (op == OP_ADD) {
        list_add (&items[id].l, H);
        lm_insert (mh, 0, id);
      } else {
        rust_helper_list_add_tail (&items[id].l, H);
        lm_insert (mh, mh->n, id);
      }
      items[id].where = which;
      break;
    }
    case OP_DEL:
    case OP_DEL_INIT: {
      if (mh->n == 0)
        break;
      int i = hegel_draw_int (tc, 0, mh->n - 1);
      struct item * it = &items[mh->v[i]];
      if (op == OP_DEL) {
        list_del (&it->l);
        HEGEL_ASSERT (it->l.next == LIST_POISON1 && it->l.prev == LIST_POISON2,
                      "list_del did not poison the entry");
      } else {
        list_del_init (&it->l);
        HEGEL_ASSERT (list_empty (&it->l), "list_del_init left the entry non-empty");
      }
      lm_remove (mh, i);
      it->where = 0;
      break;
    }
    case OP_MOVE:
    case OP_MOVE_TAIL: {
      /* an entry of either list onto the head / tail of H */
      lmodel * src = hegel_draw_bool (tc) ? mh : mo;
      if (src->n == 0)
        break;
      int i = hegel_draw_int (tc, 0, src->n - 1);
      int id = src->v[i];
      lm_remove (src, i);
      if (op == OP_MOVE) {
        list_move (&items[id].l, H);
        lm_insert (mh, 0, id);
      } else {
        list_move_tail (&items[id].l, H);
        lm_insert (mh, mh->n, id);
      }
      items[id].where = which;
      break;
    }
    case OP_REPLACE: {
      if (mh->n == 0)
        break;
      int nid = pick_free (tc);
      if (nid < 0)
        break;
      int i = hegel_draw_int (tc, 0, mh->n - 1);
      struct item * old = &items[mh->v[i]];
      if (hegel_draw_bool (tc)) {
        list_replace_init (&old->l, &items[nid].l);
        HEGEL_ASSERT (list_empty (&old->l), "list_replace_init left the old entry linked");
      } else {
        list_replace (&old->l, &items[nid].l);
      }
      old->where = 0;
      items[nid].where = which;
      mh->v[i] = nid;
      break;
    }
    case OP_SWAP: {
      /* two distinct entries, anywhere in A or B */
      lmodel * m1 = hegel_draw_bool (tc) ? mh : mo, * m2 = hegel_draw_bool (tc) ? mh : mo;
      if (m1->n == 0 || m2->n == 0)
        break;
      int i1 = hegel_draw_int (tc, 0, m1->n - 1), i2 = hegel_draw_int (tc, 0, m2->n - 1);
      if (m1 == m2 && i1 == i2)
        break;
      int id1 = m1->v[i1], id2 = m2->v[i2];
      list_swap (&items[id1].l, &items[id2].l);
      m1->v[i1] = id2;
      m2->v[i2] = id1;
      int w1 = items[id1].where;
      items[id1].where = items[id2].where;
      items[id2].where = w1;
      break;
    }
    case OP_ROTATE_LEFT:
      list_rotate_left (H);
      if (mh->n > 0) {
        int id = mh->v[0];
        lm_remove (mh, 0);
        lm_insert (mh, mh->n, id);
      }
      break;
    case OP_ROTATE_TO_FRONT: {
      if (mh->n == 0)
        break;
      int i = hegel_draw_int (tc, 0, mh->n - 1);
      list_rotate_to_front (&items[mh->v[i]].l, H);
      int tmp[NITEMS];
      for (int k = 0; k < mh->n; k++)
        tmp[k] = mh->v[(i + k) % mh->n];
      memcpy (mh->v, tmp, (size_t) mh->n * sizeof (int));
      break;
    }
    case OP_BULK_MOVE_TAIL: {
      if (mh->n == 0)
        break;
      int i = hegel_draw_int (tc, 0, mh->n - 1);
      int j = hegel_draw_int (tc, i, mh->n - 1);
      list_bulk_move_tail (H, &items[mh->v[i]].l, &items[mh->v[j]].l);
      int tmp[NITEMS], t = 0;
      for (int k = 0; k < mh->n; k++)
        if (k < i || k > j)
          tmp[t++] = mh->v[k];
      for (int k = i; k <= j; k++)
        tmp[t++] = mh->v[k];
      memcpy (mh->v, tmp, (size_t) mh->n * sizeof (int));
      break;
    }
    case OP_CUT_POSITION:
    case OP_CUT_BEFORE: {
      /* entry: an item of H, or H itself (index mh->n) */
      int e = hegel_draw_int (tc, 0, mh->n);
      struct list_head * entry = e == mh->n ? H : &items[mh->v[e]].l;
      int moved;   /* how many leading entries leave H for C */
      INIT_LIST_HEAD (&C);
      if (op == OP_CUT_POSITION) {
        list_cut_position (&C, H, entry);
        moved = e == mh->n ? 0 : e + 1;
      } else {
        list_cut_before (&C, H, entry);
        moved = e;          /* up to but excluding entry; all if entry == H */
      }
      lmodel mc = { .n = 0 };
      for (int k = 0; k < moved; k++)
        lm_insert (&mc, mc.n, mh->v[k]);
      for (int k = 0; k < moved; k++)
        lm_remove (mh, 0);
      for (int k = 0; k < mc.n; k++)
        items[mc.v[k]].where = 3;
      check_list ("C", &C, &mc, 3);
      check_list (which == 1 ? "A" : "B", H, mh, which);
      /* hand C over to the other list, at its tail or head */
      bool tail = hegel_draw_bool (tc);
      if (tail) {
        list_splice_tail_init (&C, O);
        for (int k = 0; k < mc.n; k++)
          lm_insert (mo, mo->n, mc.v[k]);
      } else {
        list_splice_init (&C, O);
        for (int k = 0; k < mc.n; k++)
          lm_insert (mo, k, mc.v[k]);
      }
      for (int k = 0; k < mc.n; k++)
        items[mc.v[k]].where = other;
      HEGEL_ASSERT (list_empty (&C), "splice_*_init left the scratch list non-empty");
      break;
    }
    case OP_SPLICE:
    case OP_SPLICE_INIT: {
      /* all of O into H, at H's head or tail */
      bool tail = hegel_draw_bool (tc);
      if (op == OP_SPLICE) {
        if (tail)
          list_splice_tail (O, H);
        else
          list_splice (O, H);
        rust_helper_INIT_LIST_HEAD (O);   /* O is stale after a plain splice */
      } else {
        if (tail)
          list_splice_tail_init (O, H);
        else
          list_splice_init (O, H);
      }
      for (int k = 0; k < mo->n; k++) {
        items[mo->v[k]].where = which;
        lm_insert (mh, tail ? mh->n : k, mo->v[k]);
      }
      mo->n = 0;
      break;
    }
    }
    check_list ("A", &A, &ma, 1);
    check_list ("B", &B, &mb, 2);
  }
}

/* hlist: add_head / add_before / add_behind / del / del_init / move_list /
** splice_init against an array model, unhashed state included. */
static void
check_hlist (const char * name, struct hlist_head * h, const lmodel * m)
{
  int i = 0;
  struct hlist_node ** pprev = &h->first;
  for (struct hlist_node * p = h->first; p; p = p->next) {
    HEGEL_ASSERT (i < m->n, "hlist %s: longer than the model", name);
    HEGEL_ASSERT (hlist_entry (p, struct item, h)->id == m->v[i], "hlist %s position %d wrong",
                  name, i);
    HEGEL_ASSERT (p->pprev == pprev, "hlist %s position %d: bad pprev", name, i);
    HEGEL_ASSERT (!hlist_unhashed (p), "hlist %s: a linked node reads unhashed", name);
    pprev = &p->next;
    i++;
  }
  HEGEL_ASSERT (i == m->n, "hlist %s: %d nodes, model %d", name, i, m->n);
  HEGEL_ASSERT (hlist_empty (h) == (m->n == 0), "hlist %s: hlist_empty wrong", name);
  HEGEL_ASSERT (hlist_count_nodes (h) == (size_t) m->n, "hlist %s: count wrong", name);
  if (m->n == 1)
    HEGEL_ASSERT (hlist_is_singular_node (h->first, h), "hlist %s: singular node not seen", name);
}

static void
test_hlist_model (hegel_testcase * tc)
{
  struct hlist_head HA = HLIST_HEAD_INIT, HB = HLIST_HEAD_INIT;
  lmodel ma = { .n = 0 }, mb = { .n = 0 };
  memset (items, 0, sizeof items);
  for (int i = 0; i < NITEMS; i++) {
    items[i].id = i;
    INIT_HLIST_NODE (&items[i].h);
  }
  int n_ops = hegel_draw_int (tc, 1, 80);
  for (int step = 0; step < n_ops; step++) {
    int op = hegel_draw_int (tc, 0, 6);
    bool onA = hegel_draw_bool (tc);
    struct hlist_head * H = onA ? &HA : &HB, * O = onA ? &HB : &HA;
    lmodel * mh = onA ? &ma : &mb, * mo = onA ? &mb : &ma;
    char note[64];
    snprintf (note, sizeof note, "hstep %d: op %d on %c", step, op, onA ? 'A' : 'B');
    hegel_note (tc, note);
    switch (op) {
    case 0: case 1: case 2: {      /* add_head / add_before / add_behind */
      int id = pick_free (tc);
      if (id < 0)
        break;
      HEGEL_ASSERT (hlist_unhashed (&items[id].h), "a free node reads hashed");
      if (op == 0 || mh->n == 0) {
        hlist_add_head (&items[id].h, H);
        lm_insert (mh, 0, id);
      } else {
        int i = hegel_draw_int (tc, 0, mh->n - 1);
        if (op == 1) {
          hlist_add_before (&items[id].h, &items[mh->v[i]].h);
          lm_insert (mh, i, id);
        } else {
          hlist_add_behind (&items[id].h, &items[mh->v[i]].h);
          lm_insert (mh, i + 1, id);
        }
      }
      items[id].where = onA ? 1 : 2;
      break;
    }
    case 3: case 4: {              /* del (then re-init) / del_init */
      if (mh->n == 0)
        break;
      int i = hegel_draw_int (tc, 0, mh->n - 1);
      struct item * it = &items[mh->v[i]];
      if (op == 3) {
        hlist_del (&it->h);
        INIT_HLIST_NODE (&it->h);
      } else {
        hlist_del_init (&it->h);
        hlist_del_init (&it->h);   /* a second del_init of an unhashed node is a no-op */
      }
      HEGEL_ASSERT (hlist_unhashed (&it->h), "deleted node reads hashed");
      lm_remove (mh, i);
      it->where = 0;
      break;
    }
    case 5:                        /* move_list: O <- H when O is empty */
      if (mo->n != 0)
        break;
      hlist_move_list (H, O);
      *mo = *mh;
      mh->n = 0;
      for (int k = 0; k < mo->n; k++)
        items[mo->v[k]].where = onA ? 2 : 1;
      break;
    case 6: {                      /* splice_init: all of H in front of O */
      if (mh->n == 0)
        break;
      hlist_splice_init (H, &items[mh->v[mh->n - 1]].h, O);
      for (int k = 0; k < mh->n; k++) {
        lm_insert (mo, k, mh->v[k]);
        items[mh->v[k]].where = onA ? 2 : 1;
      }
      mh->n = 0;
      break;
    }
    }
    check_hlist ("A", &HA, &ma);
    check_hlist ("B", &HB, &mb);
  }
}

int
main (void)
{
  hegel_run_test_n (test_list_model, 1500);
  hegel_run_test_n (test_hlist_model, 1000);
  return 0;
}
