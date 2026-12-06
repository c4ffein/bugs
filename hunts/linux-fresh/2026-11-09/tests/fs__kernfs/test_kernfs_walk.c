/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* kernfs_walk_and_get_ns / kernfs_walk_ns / kernfs_find_ns (fs/kernfs/dir.c).
**
** kernfs_walk_ns splits a '/'-separated path (relative to @parent), skipping
** empty components, and descends one kernfs_find_ns per component.  A model
** walk predicts the answer: for each name, the live child with that name, or
** NULL once a component is missing.  Properties:
**  - walking the exact path of any node from any ancestor returns that node
**    (with a reference), whatever the name hash;
**  - walking a path with extra, leading, trailing or doubled slashes reaches
**    the same node (empty components are ignored);
**  - walking an arbitrary path returns exactly the model's answer;
**  - a component that names a file (non-dir) stops the descent there: a path
**    continuing past a file resolves to NULL.
** The name hash is drawn, including modes that collide, so lookup must rely on
** the full (hash, ns, name) comparison, not the hash alone. */

#include "kernfs_gen.h"

/* Join the model path of @to, relative to @from, into buf with '/'.  Returns
** the number of components. */
static int kh_join_path (const struct kh_tree *t, int to, int from, char *buf, size_t cap)
{
  int chain[KH_MAX + 1], n = 0, k;
  size_t len = 0;
  int i = to;
  while (i != from && i > 0) {
    chain[n++] = i;
    i = t->nodes[i].parent;
  }
  buf[0] = '\0';
  for (k = n - 1; k >= 0; k--) {
    int r = snprintf (buf + (len < cap ? len : cap - 1), len < cap ? cap - len : 1,
                      k == n - 1 ? "%s" : "/%s", t->nodes[chain[k]].name);
    len += (size_t) (r > 0 ? r : 0);
  }
  return n;
}

/* Model walk: parent + '/'-split path, skipping empty components. -1 = NULL. */
static int kh_model_walk (const struct kh_tree *t, int parent, const char *path)
{
  char tmp[600];
  char *p, *name, *save;
  int cur = parent;
  snprintf (tmp, sizeof tmp, "%s", path);
  p = tmp;
  for (name = kshim_strsep (&p, "/"); name; name = kshim_strsep (&p, "/")) {
    if (*name == '\0')
      continue;
    if (cur < 0)
      return -1;
    cur = kh_find_child (t, cur, name, 0);
  }
  return cur;
}

static void test_walk (hegel_testcase *tc)
{
  struct kh_tree t;
  int from, to, found_model, rounds, r;
  char path[600];
  struct kernfs_node *kn;

  kh_begin (tc, &t, 0);
  kshim_hash_mode = hegel_draw_int (tc, 0, 3);
  kh_gen_tree (&t, 20, 10, "abc", false);

  /* exact path from an ancestor */
  to = hegel_draw_int (tc, 1, t.n - 1);
  from = hegel_draw_int (tc, 0, t.n - 1);
  if (!kh_is_ancestor (&t, from, to))
    from = 0;
  kh_join_path (&t, to, from, path, sizeof path);
  kn = kernfs_walk_and_get (t.nodes[from].kn, path);
  HEGEL_ASSERT (kn == t.nodes[to].kn,
                "exact path from #%d to #%d (\"%s\") resolved to #%d", from, to, path,
                kn ? kh_index_of (&t, kn) : -1);
  kernfs_put (kn);

  /* the same path, slashes mangled */
  {
    char mangled[700];
    size_t j = 0, i;
    size_t len = strlen (path);
    if (hegel_draw_bool (tc))
      mangled[j++] = '/';                 /* leading */
    for (i = 0; i < len && j < sizeof mangled - 2; i++) {
      mangled[j++] = path[i];
      if (path[i] == '/' && hegel_draw_bool (tc))
        mangled[j++] = '/';               /* doubled */
    }
    if (hegel_draw_bool (tc))
      mangled[j++] = '/';                 /* trailing */
    mangled[j] = '\0';
    kn = kernfs_walk_and_get (t.nodes[from].kn, mangled);
    HEGEL_ASSERT (kn == t.nodes[to].kn,
                  "mangled path \"%s\" from #%d resolved to #%d, expected #%d",
                  mangled, from, kn ? kh_index_of (&t, kn) : -1, to);
    kernfs_put (kn);
  }

  /* arbitrary paths */
  rounds = hegel_draw_int (tc, 1, 4);
  for (r = 0; r < rounds; r++) {
    int parent = hegel_draw_int (tc, 0, t.n - 1);
    int comps = hegel_draw_int (tc, 1, 4), c;
    char name[8];
    size_t j = 0;
    path[0] = '\0';
    for (c = 0; c < comps; c++) {
      int len = kh_gen_name (tc, name, sizeof name, 3, "abz");
      if (c)
        path[j++] = '/';
      memcpy (path + j, name, (size_t) len + 1);
      j += (size_t) len;
    }
    found_model = kh_model_walk (&t, parent, path);
    kn = kernfs_walk_and_get (t.nodes[parent].kn, path);
    HEGEL_ASSERT (kn == (found_model < 0 ? NULL : t.nodes[found_model].kn),
                  "walk(#%d, \"%s\") = #%d, model #%d", parent, path,
                  kn ? kh_index_of (&t, kn) : -1, found_model);
    kernfs_put (kn);
  }
  kh_check (&t);
  kh_end (&t);
}

int main (void)
{
  hegel_run_test_n (test_walk, 1500);
  return 0;
}
