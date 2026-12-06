/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Model test of the kernfs hierarchy (fs/kernfs/dir.c, symlink.c).
**
** A random sequence of kernfs_create_dir / kernfs_create_empty_dir / file
** creation / kernfs_create_link / kernfs_remove / kernfs_remove_by_name /
** kernfs_rename (moves included) / kernfs_find_and_get runs against a plain
** model.  Every return code must be what the model predicts (-EEXIST,
** -ENOENT under a removed or empty dir, ...), and after every step:
**  - each directory's sibling rbtree is a valid red-black tree, sorted by
**    (hash, ns, name), holding exactly the model's live children;
**  - dir.subdirs counts the directory children;
**  - names, parent pointers and hashes match the model;
**  - every node's refcount is exactly base + the test's + one per child + one
**    per symlink targeting it;
**  - removed nodes are unlinked, KERNFS_REMOVING and fully deactivated.
** At the end, kernfs_destroy_root plus a grace period frees everything.
** The name hash is drawn among a mixing hash and three colliding ones. */

#include "kernfs_harness.h"

static const char *ALPHA = "ab";

static void test_tree_model (hegel_testcase *tc)
{
  struct kh_tree t;
  int nops, op;
  char name[8];

  kh_begin (tc, &t, 0);
  kshim_hash_mode = hegel_draw_int (tc, 0, 3);
  nops = hegel_draw_int (tc, 1, 40);

  for (op = 0; op < nops; op++) {
    int kind = hegel_draw_int (tc, 0, 7);
    int p, i;
    switch (kind) {
    case 0: case 1: case 2: case 3:
      if (t.n >= KH_MAX)
        break;
      p = kh_pick (&t, 0, kh_is_dir);
      kh_gen_name (tc, name, sizeof name, 3, ALPHA);
      if (kind == 0)
        kh_op_mkdir (&t, p, name, false);
      else if (kind == 1)
        kh_op_mkdir (&t, p, name, true);
      else if (kind == 2)
        kh_op_file (&t, p, name);
      else {
        i = kh_pick (&t, 1, NULL);
        if (i < 0)
          break;
        kh_op_link (&t, p, name, i);
      }
      break;
    case 4:
      i = kh_pick (&t, 1, NULL);
      if (i >= 0)
        kh_op_remove (&t, i);
      break;
    case 5:
      p = kh_pick (&t, 0, kh_is_dir);
      kh_gen_name (tc, name, sizeof name, 3, ALPHA);
      kh_op_remove_by_name (&t, p, name);
      break;
    case 6:
      i = kh_pick (&t, 1, NULL);
      if (i < 0)
        break;
      p = kh_pick (&t, 0, kh_is_dir);
      if (kh_is_ancestor (&t, i, p))
        break;              /* moving under itself: not a valid request */
      kh_gen_name (tc, name, sizeof name, 3, ALPHA);
      if (hegel_draw_int (tc, 0, 3) == 0 && t.nodes[i].alive)
        strcpy (name, t.nodes[i].name);    /* pure move, or a no-op */
      kh_op_rename (&t, i, p, name);
      break;
    case 7: {
      struct kernfs_node *kn;
      int want;
      p = kh_pick (&t, 0, kh_is_dir);
      kh_gen_name (tc, name, sizeof name, 3, ALPHA);
      want = kh_find_child (&t, p, name, 0);
      kn = kernfs_find_and_get (t.nodes[p].kn, name);
      HEGEL_ASSERT (kn == (want >= 0 ? t.nodes[want].kn : NULL),
                    "kernfs_find_and_get(#%d, \"%s\") = #%d, model #%d", p, name,
                    kn ? kh_index_of (&t, kn) : -1, want);
      kernfs_put (kn);
      break;
    }
    }
    kshim_rcu_flush ();
    kh_check (&t);
  }
  kh_end (&t);
}

int main (void)
{
  hegel_run_test_n (test_tree_model, 1500);
  return 0;
}
