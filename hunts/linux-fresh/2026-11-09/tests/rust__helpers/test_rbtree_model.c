/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rust/helpers/rbtree.c (rust_helper_rb_link_node / _rb_first / _rb_last)
** over the real lib/rbtree.c and include/linux/rbtree.h, against a sorted
** array model.  A random sequence of operations on a plain rb_root:
**   - link: the Rust RBTree's insert (descend, rust_helper_rb_link_node,
**     rb_insert_color);
**   - rb_add (equal keys go right: insertion order is kept);
**   - rb_find_add (a key already present returns that node, inserts nothing);
**   - rb_erase, then reinsertion of erased nodes;
**   - rb_replace_node;
**   - rb_find / rb_find_first / rb_next_match on a drawn key.
** After every operation: red-black rules, parent links, node count,
** rb_first / rb_last (helpers and inlines), rb_next / rb_prev walks and
** the postorder walk all agree with the model. */
#include "hegel_c.h"

#define __rust_helper
#include "rust/helpers/rbtree.c"
#include "lib/rbtree.c"
#include "rb_check.h"

#define OFF_NODE offsetof (struct item, node)

static bool
less_ks (struct rb_node * a, const struct rb_node * b)
{
  return item_cmp (rb_item (a, OFF_NODE), rb_item (b, OFF_NODE)) < 0;
}

/* rb_add's own ordering: the key only (ties go right). */
static bool
less_key (struct rb_node * a, const struct rb_node * b)
{
  return rb_item (a, OFF_NODE)->key < rb_item (b, OFF_NODE)->key;
}

static int
cmp_node_key (struct rb_node * a, const struct rb_node * b)
{
  int ka = rb_item (a, OFF_NODE)->key, kb = rb_item (b, OFF_NODE)->key;
  return ka < kb ? -1 : ka > kb;
}

static int
cmp_key (const void * key, const struct rb_node * n)
{
  int k = *(const int *) key, nk = rb_item (n, OFF_NODE)->key;
  return k < nk ? -1 : k > nk;
}

/* The Rust RBTree insert: descend, then link with the helper. */
static void
rust_style_insert (struct rb_root * root, struct item * it)
{
  struct rb_node ** link = &root->rb_node, * parent = NULL;
  while (*link) {
    parent = *link;
    if (less_ks (&it->node, parent))
      link = &parent->rb_left;
    else
      link = &parent->rb_right;
  }
  rust_helper_rb_link_node (&it->node, parent, link);
  rb_insert_color (&it->node, root);
}

enum { OP_LINK, OP_ADD, OP_FIND_ADD, OP_ERASE, OP_REINSERT, OP_REPLACE, OP_FIND, OP_N };
static const char * const op_name[OP_N] = {
  "link", "rb_add", "rb_find_add", "rb_erase", "reinsert", "rb_replace_node", "find",
};

static void
test_rbtree_model (hegel_testcase * tc)
{
  struct rb_root root = RB_ROOT;
  rb_model m = { .n = 0 };
  struct item * erased[RB_MAX_ITEMS];
  int n_erased = 0, n_alloc = 0;
  unsigned seq = 0;
  int key_max = hegel_draw_int (tc, 0, 1) ? 8 : 1000;   /* dense keys: many ties */
  int n_ops = hegel_draw_int (tc, 1, 120);

  for (int step = 0; step < n_ops; step++) {
    int op = hegel_draw_int (tc, 0, OP_N - 1);
    char note[96];
    snprintf (note, sizeof note, "step %d: %s (tree size %d)", step, op_name[op], m.n);
    hegel_note (tc, note);

    switch (op) {
    case OP_LINK:
    case OP_ADD:
    case OP_FIND_ADD: {
      if (n_alloc >= RB_MAX_ITEMS - 1 || m.n >= RB_MAX_ITEMS - 1)
        break;
      struct item * it = hegel_alloc (tc, sizeof *it);
      n_alloc++;
      it->key = hegel_draw_int (tc, 0, key_max);
      it->seq = ++seq;
      if (op == OP_LINK) {
        rust_style_insert (&root, it);
      } else if (op == OP_ADD) {
        rb_add (&it->node, &root, less_key);
      } else {
        int at = model_find_key (&m, it->key);
        struct rb_node * got = rb_find_add (&it->node, &root, cmp_node_key);
        if (at >= 0) {
          HEGEL_ASSERT (got != NULL, "rb_find_add inserted key %d already present", it->key);
          HEGEL_ASSERT (rb_item (got, OFF_NODE)->key == it->key,
                        "rb_find_add returned key %d for key %d",
                        rb_item (got, OFF_NODE)->key, it->key);
          break;   /* not inserted */
        }
        HEGEL_ASSERT (got == NULL, "rb_find_add returned a node for absent key %d", it->key);
      }
      it->in = 1;
      model_insert (&m, it);
      break;
    }
    case OP_ERASE: {
      if (m.n == 0)
        break;
      int i = hegel_draw_int (tc, 0, m.n - 1);
      struct item * it = m.v[i];
      rb_erase (&it->node, &root);
      RB_CLEAR_NODE (&it->node);
      HEGEL_ASSERT (RB_EMPTY_NODE (&it->node), "RB_CLEAR_NODE did not mark the node empty");
      HEGEL_ASSERT (rb_next (&it->node) == NULL && rb_prev (&it->node) == NULL,
                    "rb_next/rb_prev of a cleared node is not NULL");
      it->in = 0;
      model_remove_at (&m, i);
      erased[n_erased++] = it;
      break;
    }
    case OP_REINSERT: {
      if (n_erased == 0)
        break;
      int j = hegel_draw_int (tc, 0, n_erased - 1);
      struct item * it = erased[j];
      erased[j] = erased[--n_erased];
      it->seq = ++seq;       /* it goes in as the newest of its key */
      if (hegel_draw_bool (tc))
        rust_style_insert (&root, it);
      else
        rb_add (&it->node, &root, less_key);
      it->in = 1;
      model_insert (&m, it);
      break;
    }
    case OP_REPLACE: {
      if (m.n == 0 || n_alloc >= RB_MAX_ITEMS - 1)
        break;
      int i = hegel_draw_int (tc, 0, m.n - 1);
      struct item * old = m.v[i];
      struct item * nw = hegel_alloc (tc, sizeof *nw);
      n_alloc++;
      nw->key = old->key;
      nw->seq = old->seq;    /* same place in the order */
      rb_replace_node (&old->node, &nw->node, &root);
      old->in = 0;
      nw->in = 1;
      m.v[i] = nw;
      break;
    }
    case OP_FIND: {
      int key = hegel_draw_int (tc, 0, key_max);
      int first = model_find_key (&m, key);
      struct rb_node * any = rb_find (&key, &root, cmp_key);
      struct rb_node * lm = rb_find_first (&key, &root, cmp_key);
      if (first < 0) {
        HEGEL_ASSERT (any == NULL && lm == NULL, "found absent key %d", key);
        break;
      }
      HEGEL_ASSERT (any != NULL && rb_item (any, OFF_NODE)->key == key,
                    "rb_find missed present key %d", key);
      HEGEL_ASSERT (rb_item (lm, OFF_NODE) == m.v[first],
                    "rb_find_first(%d) is not the leftmost match", key);
      int i = first;
      for (struct rb_node * n = lm; n; n = rb_next_match (&key, n, cmp_key), i++)
        HEGEL_ASSERT (i < m.n && rb_item (n, OFF_NODE) == m.v[i],
                      "rb_next_match chain for key %d diverges at %d", key, i - first);
      HEGEL_ASSERT (i == m.n || m.v[i]->key != key,
                    "rb_next_match chain for key %d stopped early", key);
      break;
    }
    }
    rb_validate (&root, &m, OFF_NODE);
  }
}

int
main (void)
{
  hegel_run_test_n (test_rbtree_model, 1000);
  return 0;
}
