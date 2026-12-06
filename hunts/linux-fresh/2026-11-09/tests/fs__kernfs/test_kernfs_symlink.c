/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* kernfs_create_link / kernfs_get_target_path / kernfs_getlink /
** kernfs_iop_get_link (fs/kernfs/symlink.c).
**
** A symlink stores a target node; reading it yields a *relative* path from the
** directory holding the link to the target (so many "../" then the target's
** names).  Rather than re-derive the exact string, this test uses a resolve
** oracle: it parses the returned path and walks it through the model — up one
** level per "../", down one child per name — and asserts it lands on the
** target.  That is the defining property of a correct relative symlink and it
** catches an off-by-one in the "../" count or the name fill as a wrong
** destination (or a crash / OOB under ASan on the raw buffer).
**
** Also checked: the returned path has only "../" as a prefix (no leading '/'),
** every name component is a real live edge, and the PAGE_SIZE link body is
** freed by its delayed_call (no leak). */

#include "kernfs_gen.h"

/* Resolve a relative path from directory @parent through the model.
** Returns the landing node index, or -1 if a component is missing. */
static int kh_resolve_rel (const struct kh_tree *t, int parent, const char *path, char *why,
                           size_t whyn)
{
  char tmp[PAGE_SIZE];
  char *p, *name;
  int cur = parent;
  bool seen_name = false;
  snprintf (tmp, sizeof tmp, "%s", path);
  p = tmp;
  for (name = kshim_strsep (&p, "/"); name; name = kshim_strsep (&p, "/")) {
    if (*name == '\0') {
      snprintf (why, whyn, "empty path component in \"%s\"", path);
      return -2;
    }
    if (strcmp (name, "..") == 0) {
      if (seen_name) {
        snprintf (why, whyn, "\"..\" after a name in \"%s\"", path);
        return -2;
      }
      if (t->nodes[cur].parent >= 0)
        cur = t->nodes[cur].parent;    /* above the root clamps at the root */
      continue;
    }
    seen_name = true;
    cur = kh_find_child (t, cur, name, 0);
    if (cur < 0)
      return -1;
  }
  return cur;
}

static void test_symlink (hegel_testcase *tc)
{
  struct kh_tree t;
  int parent, target, li;
  char name[8];
  struct kernfs_node *link;

  kh_begin (tc, &t, 0);
  kh_gen_tree (&t, 22, 8, "abc", false);

  parent = kh_pick (&t, 0, kh_is_alive_dir);
  if (parent < 0)
    parent = 0;
  /* a target strictly below the tree root and not an ancestor of @parent, so a
  ** relative path exists (kernfs_get_target_path returns -EINVAL otherwise). */
  target = -1;
  {
    int tries, cand;
    for (tries = 0; tries < t.n; tries++) {
      cand = hegel_draw_int (tc, 1, t.n - 1);
      if (t.nodes[cand].alive && kh_depth (&t, cand) >= 1 && !kh_is_ancestor (&t, cand, parent)) {
        target = cand;
        break;
      }
    }
  }
  if (target < 0) {
    kh_end (&t);
    hegel_assume (tc, 0);
    return;
  }

  kh_gen_name (tc, name, sizeof name, 4, "lmno");
  hegel_assume (tc, kh_find_child (&t, parent, name, 0) < 0);  /* a fresh name */
  {
    char note[160];
    snprintf (note, sizeof note, "link \"%s\" in dir #%d -> target #%d (depth %d)",
              name, parent, target, kh_depth (&t, target));
    hegel_note (tc, note);
  }
  link = kernfs_create_link (t.nodes[parent].kn, name, t.nodes[target].kn);
  HEGEL_ASSERT (!IS_ERR (link), "kernfs_create_link failed: %ld", PTR_ERR (link));
  li = kh_add_model (&t, link, parent, name, KERNFS_LINK, 0);
  t.nodes[li].target = target;
  kh_check (&t);

  /* read the link through kernfs_iop_get_link */
  {
    struct inode inode;
    struct dentry dentry;
    struct delayed_call done = { 0 };
    const char *body;
    memset (&inode, 0, sizeof inode);
    memset (&dentry, 0, sizeof dentry);
    inode.i_private = link;
    body = kernfs_iop_get_link (&dentry, &inode, &done);
    HEGEL_ASSERT (!IS_ERR (body), "kernfs_iop_get_link failed: %ld", PTR_ERR (body));
    HEGEL_ASSERT (body[0] != '/', "relative symlink body starts with '/': \"%s\"", body);
    {
      char why[200] = "";
      int landed = kh_resolve_rel (&t, parent, body, why, sizeof why);
      HEGEL_ASSERT (landed != -2, "symlink body \"%s\": %s", body, why);
      HEGEL_ASSERT (landed == target,
                    "symlink \"%s\" from dir #%d resolves to #%d, target is #%d",
                    body, parent, landed, target);
    }
    if (done.fn)
      done.fn (done.arg);           /* the delayed_call frees the PAGE_SIZE body */
  }

  kh_check (&t);
  kh_end (&t);
}

int main (void)
{
  hegel_run_test_n (test_symlink, 1500);
  return 0;
}
