/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* kernfs_fop_readdir / kernfs_dir_pos / kernfs_dir_next_pos (fs/kernfs/dir.c).
**
** readdir emits a directory's children ordered by (hash, ns, name) and resumes
** across calls keyed by the hash of the last entry (ctx->pos) plus its name.
** The hard case is colliding hashes: several entries share a key, so resume
** must use the name to land after the right one and still emit each exactly
** once.  This test draws the name hash among mixing and colliding modes.
**
** Properties:
**  - a readdir that accepts every entry emits "." and ".." once each, then
**    exactly the directory's live children, each once, in non-decreasing hash
**    order, with the model's inode number and d_type;
**  - the same readdir driven with a small, drawn per-call budget (paused and
**    resumed until ctx->pos reaches INT_MAX) emits the very same set of child
**    names, each exactly once — no entry skipped or repeated across the
**    resume boundary. */

#include "kernfs_gen.h"

/* Live ns-0 children of dir d, as a set of names. */
struct kh_expected {
  int idx[KH_RMAX];
  int n;
};
static void kh_expected_children (const struct kh_tree *t, int d, struct kh_expected *e)
{
  int j;
  e->n = 0;
  for (j = 1; j < t->n; j++)
    if (t->nodes[j].alive && t->nodes[j].parent == d && t->nodes[j].ns == 0
        && e->n < KH_RMAX)
      e->idx[e->n++] = j;
}

static int kh_expected_find (const struct kh_tree *t, const struct kh_expected *e,
                             const char *name)
{
  int k;
  for (k = 0; k < e->n; k++)
    if (strcmp (t->nodes[e->idx[k]].name, name) == 0)
      return e->idx[k];
  return -1;
}

static void test_readdir (hegel_testcase *tc)
{
  struct kh_tree t;
  struct kh_dirfile f;
  struct kh_reader r;
  struct kh_expected exp;
  int d, k, seen[KH_RMAX];
  struct kernfs_node *dir;

  kh_begin (tc, &t, 0);
  kshim_hash_mode = hegel_draw_int (tc, 0, 3);
  kh_gen_tree (&t, 24, 8, "abc", true);

  d = kh_pick (&t, 0, kh_is_alive_dir);
  if (d < 0)
    d = 0;
  dir = t.nodes[d].kn;
  kh_expected_children (&t, d, &exp);

  /* pass 1: accept everything */
  kh_dirfile_open (&f, dir, NULL);
  kh_reader_init (&r, tc);
  r.budget = INT_MAX;
  HEGEL_ASSERT (kernfs_dir_fops.iterate_shared (&f.file, &r.ctx) == 0, "readdir returned error");
  HEGEL_ASSERT (r.dots == 1 && r.dotdots == 1, "dir #%d: emitted %d '.' and %d '..'",
                d, r.dots, r.dotdots);
  HEGEL_ASSERT (!r.overflow, "dir #%d: more entries than the reader can hold", d);
  HEGEL_ASSERT (r.n == exp.n, "dir #%d: readdir emitted %d children, model has %d",
                d, r.n, exp.n);
  for (k = 0; k < r.n; k++) {
    int i = kh_expected_find (&t, &exp, r.names[k]);
    HEGEL_ASSERT (i >= 0, "dir #%d: readdir emitted \"%s\", not a live child", d, r.names[k]);
    HEGEL_ASSERT (r.inos[k] == kernfs_ino (t.nodes[i].kn),
                  "entry \"%s\": ino %llu, model %llu", r.names[k],
                  (unsigned long long) r.inos[k], (unsigned long long) kernfs_ino (t.nodes[i].kn));
    HEGEL_ASSERT (r.types[k] == fs_umode_to_dtype (t.nodes[i].kn->mode),
                  "entry \"%s\": d_type mismatch", r.names[k]);
    if (k) {
      int prev = kh_expected_find (&t, &exp, r.names[k - 1]);
      HEGEL_ASSERT (t.nodes[i].kn->hash >= t.nodes[prev].kn->hash,
                    "dir #%d: entries not in non-decreasing hash order (\"%s\" then \"%s\")",
                    d, r.names[k - 1], r.names[k]);
    }
  }
  /* no duplicates in pass 1 */
  for (k = 0; k < exp.n; k++)
    seen[k] = 0;
  for (k = 0; k < r.n; k++) {
    int m, c = 0;
    for (m = 0; m < r.n; m++)
      if (strcmp (r.names[m], r.names[k]) == 0)
        c++;
    HEGEL_ASSERT (c == 1, "dir #%d: \"%s\" emitted %d times in one pass", d, r.names[k], c);
  }
  kh_dirfile_close (&f);

  /* pass 2: pause/resume with a small budget */
  {
    int counts[KH_RMAX];
    int total = 0, calls = 0;
    for (k = 0; k < exp.n; k++)
      counts[k] = 0;
    kh_dirfile_open (&f, dir, NULL);
    kh_reader_init (&r, tc);
    while (r.ctx.pos != INT_MAX) {
      int before = r.n;
      r.budget = hegel_draw_int (tc, 1, 3);
      HEGEL_ASSERT (kernfs_dir_fops.iterate_shared (&f.file, &r.ctx) == 0,
                    "resumed readdir returned error");
      for (k = before; k < r.n; k++) {
        int idx = kh_expected_find (&t, &exp, r.names[k]);
        HEGEL_ASSERT (idx >= 0, "resumed readdir emitted \"%s\", not a live child", r.names[k]);
        {
          int e;
          for (e = 0; e < exp.n; e++)
            if (exp.idx[e] == idx)
              counts[e]++;
        }
        total++;
      }
      HEGEL_ASSERT (++calls <= exp.n + 8, "dir #%d: readdir did not finish in %d calls", d, calls);
      if (r.overflow)
        break;
    }
    HEGEL_ASSERT (!r.overflow, "dir #%d: resumed readdir overflowed the reader", d);
    HEGEL_ASSERT (total == exp.n, "dir #%d: resumed readdir emitted %d children, model has %d",
                  d, total, exp.n);
    for (k = 0; k < exp.n; k++)
      HEGEL_ASSERT (counts[k] == 1, "dir #%d: child \"%s\" emitted %d times across resume",
                    d, t.nodes[exp.idx[k]].name, counts[k]);
    kh_dirfile_close (&f);
  }
  kh_check (&t);
  kh_end (&t);
}

int main (void)
{
  hegel_run_test_n (test_readdir, 1500);
  return 0;
}
