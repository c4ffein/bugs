/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* kernfs_gen.h: shared generators over the kernfs_harness.h model. */

#ifndef KERNFS_GEN_H
#define KERNFS_GEN_H

#include "kernfs_harness.h"

/* A random hierarchy of up to max_nodes directories and files.  Each new
** node goes under the previous one half of the time, so deep chains are
** common.  Name collisions are allowed (the -EEXIST answer is checked).
** With removals, some nodes are dead (removed but still referenced). */
static void kh_gen_tree (struct kh_tree *t, int max_nodes, int maxname, const char *alphabet,
                         bool removals)
{
  hegel_testcase *tc = t->tc;
  int n = hegel_draw_int (tc, 0, max_nodes);
  int last_dir = 0, k;
  char name[300];

  hegel_start_span (tc, HEGEL_SPAN_LIST);
  for (k = 0; k < n && t->n < KH_MAX; k++) {
    int parent, kind, i;
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    parent = hegel_draw_bool (tc) ? last_dir : kh_pick (t, 0, kh_is_alive_dir);
    if (parent < 0)
      parent = 0;
    kh_gen_name (tc, name, sizeof name, maxname, alphabet);
    kind = hegel_draw_int (tc, 0, 3);
    if (kind == 3) {
      i = kh_op_file (t, parent, name);
    } else {
      i = kh_op_mkdir (t, parent, name, false);
      if (i > 0)
        last_dir = i;
    }
    hegel_stop_span (tc, 0);
  }
  hegel_stop_span (tc, 0);

  if (removals && t->n > 1 && hegel_draw_int (tc, 0, 2) == 0) {
    int victim = kh_pick (t, 1, NULL);
    if (victim > 0)
      kh_op_remove (t, victim);
  }
  kshim_rcu_flush ();
}

/* Lowest common ancestor in the model. */
static int kh_lca (const struct kh_tree *t, int a, int b)
{
  int da = kh_depth (t, a), db = kh_depth (t, b);
  while (da > db) { a = t->nodes[a].parent; da--; }
  while (db > da) { b = t->nodes[b].parent; db--; }
  while (a != b) { a = t->nodes[a].parent; b = t->nodes[b].parent; }
  return a;
}

/* What kernfs_path_from_node(to, from) documents: "/" when equal, otherwise
** "/.." once per level from @from up to the common ancestor, then
** "/name" per level down to @to.  from < 0 means the root. */
static size_t kh_expected_relpath (const struct kh_tree *t, int to, int from, char *buf,
                                   size_t cap)
{
  int common, up, chain[KH_MAX + 1], n = 0, k;
  size_t len = 0;
  if (from < 0)
    from = 0;
  if (to == from) {
    snprintf (buf, cap, "/");
    return 1;
  }
  common = kh_lca (t, to, from);
  up = kh_depth (t, from) - kh_depth (t, common);
  buf[0] = '\0';
  for (k = 0; k < up; k++)
    len += (size_t) snprintf (buf + (len < cap ? len : cap), len < cap ? cap - len : 0, "/..");
  for (k = to; k != common; k = t->nodes[k].parent)
    chain[n++] = k;
  for (k = n - 1; k >= 0; k--)
    len += (size_t) snprintf (buf + (len < cap ? len : cap), len < cap ? cap - len : 0,
                              "/%s", t->nodes[chain[k]].name);
  return len;
}

#endif /* KERNFS_GEN_H */
