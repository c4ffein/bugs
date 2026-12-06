/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The leftmost-caching variants of the rbtree the rust helpers sit on
** (include/linux/rbtree.h + lib/rbtree.c), driven in lockstep with a
** sorted-array model:
**   - rb_root_cached: rb_add_cached returns the node iff it is the new
**     leftmost; rb_erase_cached returns the new leftmost iff the erased node
**     was the leftmost; rb_replace_node_cached; rb_find_add_cached;
**     rb_first_cached is always the minimum;
**   - rb_root_linked (rb_add_linked / rb_erase_linked, the newer API that
**     also threads a prev/next list through the nodes): rb_add_linked
**     returns true iff the node is the new leftmost; rb_erase_linked returns
**     true iff the tree is still non-empty; rb_leftmost is the minimum and
**     the prev/next list equals the in-order sequence, both directions.
** Erased nodes are reinserted (after RB_CLEAR_LINKED_NODE, as the erase
** leaves them).  Both trees are fully validated after every step. */
#include "hegel_c.h"

#define __rust_helper
#include "rust/helpers/rbtree.c"
#include "lib/rbtree.c"
#include "rb_check.h"

#define OFF_C offsetof (struct item, cnode)
#define OFF_L (offsetof (struct item, lnode) + offsetof (struct rb_node_linked, node))

static bool
less_c (struct rb_node * a, const struct rb_node * b)
{
  return rb_item (a, OFF_C)->key < rb_item (b, OFF_C)->key;
}

static bool
less_l (struct rb_node * a, const struct rb_node * b)
{
  return rb_item (a, OFF_L)->key < rb_item (b, OFF_L)->key;
}

static int
cmp_c (const struct rb_node * a, const struct rb_node * b)
{
  int ka = rb_item (a, OFF_C)->key, kb = rb_item (b, OFF_C)->key;
  return ka < kb ? -1 : ka > kb;
}

static void
validate_linked (const struct rb_root_linked * t, const rb_model * m)
{
  rb_validate (&t->rb_root, m, OFF_L);
  if (m->n == 0) {
    HEGEL_ASSERT (t->rb_leftmost == NULL, "empty linked tree has a leftmost");
    return;
  }
  HEGEL_ASSERT (t->rb_leftmost == &m->v[0]->lnode, "linked rb_leftmost is not the minimum");
  HEGEL_ASSERT (t->rb_leftmost->prev == NULL, "leftmost has a prev");
  int i = 0;
  const struct rb_node_linked * last = NULL;
  for (const struct rb_node_linked * p = t->rb_leftmost; p; last = p, p = p->next, i++) {
    HEGEL_ASSERT (i < m->n, "linked list longer than the tree (%d nodes)", m->n);
    HEGEL_ASSERT (p == &m->v[i]->lnode, "linked list position %d is not in-order", i);
    HEGEL_ASSERT (p->prev == last, "prev pointer at position %d is wrong", i);
  }
  HEGEL_ASSERT (i == m->n, "linked list has %d of %d nodes", i, m->n);
}

static void
validate_cached (const struct rb_root_cached * t, const rb_model * m)
{
  rb_validate (&t->rb_root, m, OFF_C);
  if (m->n == 0)
    HEGEL_ASSERT (rb_first_cached (t) == NULL, "empty cached tree has a leftmost");
  else
    HEGEL_ASSERT (rb_first_cached (t) == &m->v[0]->cnode, "rb_first_cached is not the minimum");
}

enum { OP_ADD, OP_FIND_ADD, OP_ERASE, OP_REINSERT, OP_REPLACE, OP_N };

static void
test_cached_linked (hegel_testcase * tc)
{
  struct rb_root_cached ct = RB_ROOT_CACHED;
  struct rb_root_linked lt = RB_ROOT_LINKED;
  rb_model m = { .n = 0 };
  struct item * erased[RB_MAX_ITEMS];
  int n_erased = 0, n_alloc = 0;
  unsigned seq = 0;
  int key_max = hegel_draw_int (tc, 0, 1) ? 6 : 1000;
  int n_ops = hegel_draw_int (tc, 1, 120);

  for (int step = 0; step < n_ops; step++) {
    int op = hegel_draw_int (tc, 0, OP_N - 1);
    char note[80];
    snprintf (note, sizeof note, "step %d: op %d (size %d)", step, op, m.n);
    hegel_note (tc, note);

    switch (op) {
    case OP_ADD:
    case OP_REINSERT: {
      struct item * it;
      if (op == OP_ADD) {
        if (n_alloc >= RB_MAX_ITEMS - 1)
          break;
        it = hegel_alloc (tc, sizeof *it);
        n_alloc++;
        it->key = hegel_draw_int (tc, 0, key_max);
        RB_CLEAR_LINKED_NODE (&it->lnode);
      } else {
        if (n_erased == 0)
          break;
        int j = hegel_draw_int (tc, 0, n_erased - 1);
        it = erased[j];
        erased[j] = erased[--n_erased];
      }
      it->seq = ++seq;
      /* new leftmost iff strictly below every key present */
      bool want_left = m.n == 0 || it->key < m.v[0]->key;
      struct rb_node * cl = rb_add_cached (&it->cnode, &ct, less_c);
      bool ll = rb_add_linked (&it->lnode, &lt, less_l);
      HEGEL_ASSERT ((cl != NULL) == want_left && (cl == NULL || cl == &it->cnode),
                    "rb_add_cached returned %p for key %d (want leftmost=%d)",
                    (void *) cl, it->key, want_left);
      HEGEL_ASSERT (ll == want_left, "rb_add_linked returned %d for key %d, want %d",
                    ll, it->key, want_left);
      it->in = 1;
      model_insert (&m, it);
      break;
    }
    case OP_FIND_ADD: {
      if (n_alloc >= RB_MAX_ITEMS - 1)
        break;
      struct item * it = hegel_alloc (tc, sizeof *it);
      n_alloc++;
      it->key = hegel_draw_int (tc, 0, key_max);
      it->seq = ++seq;
      RB_CLEAR_LINKED_NODE (&it->lnode);
      int at = model_find_key (&m, it->key);
      struct rb_node * got = rb_find_add_cached (&it->cnode, &ct, cmp_c);
      if (at >= 0) {
        HEGEL_ASSERT (got && rb_item (got, OFF_C)->key == it->key,
                      "rb_find_add_cached(key %d) did not return the match", it->key);
        break;
      }
      HEGEL_ASSERT (got == NULL, "rb_find_add_cached returned a node for absent key %d", it->key);
      rb_add_linked (&it->lnode, &lt, less_l);   /* keep the trees in step */
      it->in = 1;
      model_insert (&m, it);
      break;
    }
    case OP_ERASE: {
      if (m.n == 0)
        break;
      int i = hegel_draw_int (tc, 0, m.n - 1);
      struct item * it = m.v[i];
      struct rb_node * nl = rb_erase_cached (&it->cnode, &ct);
      bool nonempty = rb_erase_linked (&it->lnode, &lt);
      model_remove_at (&m, i);
      if (i == 0)
        HEGEL_ASSERT (nl == (m.n ? &m.v[0]->cnode : NULL),
                      "rb_erase_cached of the leftmost returned the wrong new leftmost");
      else
        HEGEL_ASSERT (nl == NULL, "rb_erase_cached of a non-leftmost node returned %p", (void *) nl);
      HEGEL_ASSERT (nonempty == (m.n > 0), "rb_erase_linked returned %d with %d nodes left",
                    nonempty, m.n);
      HEGEL_ASSERT (RB_EMPTY_LINKED_NODE (&it->lnode) && !it->lnode.prev && !it->lnode.next,
                    "rb_erase_linked left the node uncleared");
      it->in = 0;
      erased[n_erased++] = it;
      break;
    }
    case OP_REPLACE: {
      /* rb_replace_node_cached on the cached tree; the linked tree has no
      ** replace, so the new item is swapped in there by erase + add. */
      if (m.n == 0 || n_alloc >= RB_MAX_ITEMS - 1)
        break;
      int i = hegel_draw_int (tc, 0, m.n - 1);
      struct item * old = m.v[i];
      struct item * nw = hegel_alloc (tc, sizeof *nw);
      n_alloc++;
      nw->key = old->key;
      nw->seq = old->seq;
      RB_CLEAR_LINKED_NODE (&nw->lnode);
      rb_replace_node_cached (&old->cnode, &nw->cnode, &ct);
      m.v[i] = nw;                 /* same place in the order */
      validate_cached (&ct, &m);
      /* linked: drop the old one; then move nw, in both trees, to the
      ** newest position of its key, and the model with it */
      (void) rb_erase_linked (&old->lnode, &lt);
      model_remove_at (&m, i);
      rb_erase_cached (&nw->cnode, &ct);
      nw->seq = ++seq;
      rb_add_cached (&nw->cnode, &ct, less_c);
      rb_add_linked (&nw->lnode, &lt, less_l);
      old->in = 0;
      nw->in = 1;
      model_insert (&m, nw);
      break;
    }
    }
    validate_cached (&ct, &m);
    validate_linked (&lt, &m);
  }
}

/* rb_replace_node_cached alone: replacing every node one by one, in a
** random order, keeps the tree, the order and the cached leftmost. */
static void
test_replace_cached (hegel_testcase * tc)
{
  struct rb_root_cached ct = RB_ROOT_CACHED;
  rb_model m = { .n = 0 };
  int n = hegel_draw_int (tc, 1, 60);
  unsigned seq = 0;
  for (int i = 0; i < n; i++) {
    struct item * it = hegel_alloc (tc, sizeof *it);
    it->key = hegel_draw_int (tc, 0, 20);
    it->seq = ++seq;
    rb_add_cached (&it->cnode, &ct, less_c);
    model_insert (&m, it);
  }
  validate_cached (&ct, &m);
  int n_rep = hegel_draw_int (tc, 1, 2 * n);
  for (int r = 0; r < n_rep; r++) {
    int i = hegel_draw_int (tc, 0, m.n - 1);
    struct item * nw = hegel_alloc (tc, sizeof *nw);
    nw->key = m.v[i]->key;
    nw->seq = m.v[i]->seq;
    rb_replace_node_cached (&m.v[i]->cnode, &nw->cnode, &ct);
    m.v[i] = nw;
    validate_cached (&ct, &m);
  }
}

int
main (void)
{
  hegel_run_test_n (test_cached_linked, 1000);
  hegel_run_test_n (test_replace_cached, 300);
  return 0;
}
