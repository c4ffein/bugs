/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shared by the rbtree tests: the item type, a sorted-array model and a
** full validator (red-black rules, parent links, in-order / reverse /
** postorder walks against the model).  Include after lib/rbtree.c, which
** brings rbtree_augmented.h (rb_is_red / rb_is_black). */
#ifndef RH_RB_CHECK_H
#define RH_RB_CHECK_H

#include "hegel_c.h"

#define RB_MAX_ITEMS 256

struct item {
  struct rb_node        node;    /* plain rb_root */
  struct rb_node        cnode;   /* rb_root_cached */
  struct rb_node_linked lnode;   /* rb_root_linked */
  int                   key;
  unsigned              seq;     /* insertion stamp: ties keep this order */
  int                   in;      /* currently in the tree(s) */
};

/* Order: key, then seq.  rb_add puts an equal key to the right, so a
** tree built with rb_add holds equal keys in insertion order. */
static int
item_cmp (const struct item * a, const struct item * b)
{
  if (a->key != b->key)
    return a->key < b->key ? -1 : 1;
  if (a->seq != b->seq)
    return a->seq < b->seq ? -1 : 1;
  return 0;
}

typedef struct {
  struct item * v[RB_MAX_ITEMS];
  int           n;
} rb_model;

static int
model_insert (rb_model * m, struct item * it)
{
  int i = 0;
  while (i < m->n && item_cmp (m->v[i], it) < 0)
    i++;
  memmove (&m->v[i + 1], &m->v[i], (size_t) (m->n - i) * sizeof m->v[0]);
  m->v[i] = it;
  m->n++;
  return i;
}

static void
model_remove_at (rb_model * m, int i)
{
  memmove (&m->v[i], &m->v[i + 1], (size_t) (m->n - i - 1) * sizeof m->v[0]);
  m->n--;
}

static int
model_find_key (const rb_model * m, int key)
{
  for (int i = 0; i < m->n; i++)
    if (m->v[i]->key == key)
      return i;
  return -1;
}

/* rb_node -> item, for a node embedded at byte offset off. */
static struct item *
rb_item (const struct rb_node * n, size_t off)
{
  return n ? (struct item *) ((char *) n - off) : NULL;
}

static int
rbv_walk (struct rb_node * n, struct rb_node * parent, int depth, int * count)
{
  if (!n)
    return 1;
  HEGEL_ASSERT (depth < 64, "tree depth %d: cycle or badly unbalanced", depth);
  HEGEL_ASSERT (rb_parent (n) == parent, "parent link of node %p is %p, want %p",
                (void *) n, (void *) rb_parent (n), (void *) parent);
  if (rb_is_red (n)) {
    HEGEL_ASSERT (!n->rb_left || rb_is_black (n->rb_left), "red node with red left child");
    HEGEL_ASSERT (!n->rb_right || rb_is_black (n->rb_right), "red node with red right child");
  }
  int lh = rbv_walk (n->rb_left, n, depth + 1, count);
  int rh = rbv_walk (n->rb_right, n, depth + 1, count);
  HEGEL_ASSERT (lh == rh, "black heights differ below a node: %d vs %d", lh, rh);
  (*count)++;
  HEGEL_ASSERT (*count <= RB_MAX_ITEMS, "more nodes than items: cycle");
  return lh + (rb_is_black (n) ? 1 : 0);
}

/* Everything checkable about a tree against the model. */
static void
rb_validate (const struct rb_root * root, const rb_model * m, size_t off)
{
  int count = 0;
  if (root->rb_node) {
    HEGEL_ASSERT (rb_parent (root->rb_node) == NULL, "root has a parent");
    HEGEL_ASSERT (rb_is_black (root->rb_node), "root is red");
  }
  rbv_walk (root->rb_node, NULL, 0, &count);
  HEGEL_ASSERT (count == m->n, "tree has %d nodes, model %d", count, m->n);
  HEGEL_ASSERT (RB_EMPTY_ROOT (root) == (m->n == 0), "RB_EMPTY_ROOT disagrees");

  /* rb_first / rb_last are the rust helpers' targets */
  struct rb_node * f = rust_helper_rb_first (root);
  struct rb_node * l = rust_helper_rb_last (root);
  HEGEL_ASSERT (f == rb_first (root) && l == rb_last (root), "helper != inline");
  if (m->n == 0) {
    HEGEL_ASSERT (!f && !l, "empty tree has first/last");
    HEGEL_ASSERT (rb_first_postorder (root) == NULL, "empty tree has a postorder first");
    return;
  }
  HEGEL_ASSERT (rb_item (f, off) == m->v[0], "rb_first is not the minimum");
  HEGEL_ASSERT (rb_item (l, off) == m->v[m->n - 1], "rb_last is not the maximum");

  int i = 0;
  for (struct rb_node * n = f; n; n = rb_next (n), i++) {
    HEGEL_ASSERT (i < m->n, "rb_next walks past the last node");
    HEGEL_ASSERT (rb_item (n, off) == m->v[i], "in-order position %d: key %d seq %u, want key %d seq %u",
                  i, rb_item (n, off)->key, rb_item (n, off)->seq, m->v[i]->key, m->v[i]->seq);
  }
  HEGEL_ASSERT (i == m->n, "rb_next walk saw %d of %d nodes", i, m->n);
  i = m->n - 1;
  for (struct rb_node * n = l; n; n = rb_prev (n), i--) {
    HEGEL_ASSERT (i >= 0, "rb_prev walks past the first node");
    HEGEL_ASSERT (rb_item (n, off) == m->v[i], "reverse position %d wrong", i);
  }
  HEGEL_ASSERT (i == -1, "rb_prev walk stopped early at %d", i);

  /* postorder: every node once, after both children */
  static unsigned char seen[RB_MAX_ITEMS];
  memset (seen, 0, sizeof seen);
  int visited = 0;
  for (struct rb_node * n = rb_first_postorder (root); n; n = rb_next_postorder (n)) {
    HEGEL_ASSERT (visited < m->n, "postorder walks more than %d nodes", m->n);
    int idx = -1;
    for (int k = 0; k < m->n; k++)
      if (rb_item (n, off) == m->v[k])
        idx = k;
    HEGEL_ASSERT (idx >= 0, "postorder reached a node not in the model");
    HEGEL_ASSERT (!seen[idx], "postorder visits a node twice");
    for (int c = 0; c < 2; c++) {
      struct rb_node * ch = c ? n->rb_right : n->rb_left;
      if (!ch)
        continue;
      int ci = -1;
      for (int k = 0; k < m->n; k++)
        if (rb_item (ch, off) == m->v[k])
          ci = k;
      HEGEL_ASSERT (ci >= 0 && seen[ci], "postorder visits a parent before its child");
    }
    seen[idx] = 1;
    visited++;
  }
  HEGEL_ASSERT (visited == m->n, "postorder saw %d of %d nodes", visited, m->n);
}

#endif
