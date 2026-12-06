/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* cgroupfs_find_mountpoint (tools/lib/api/fs/cgroup.c) copies the mount
** point of a matching line with strcpy into `char mountpoint[PATH_MAX]` on
** the stack and then into cached->mountpoint[PATH_MAX], with no length
** check; the line comes from getline() and is unbounded.  /proc/mounts
** prints mount points through seq_path, which is not limited to PATH_MAX.
** Property: for any mount table, the lookup returns 0 with a path shorter
** than maxlen, or -1, and touches no memory outside its buffers (ASan:
** stack-buffer-overflow / heap-buffer-overflow otherwise).  Paths are drawn
** up to 6000 bytes. */
#include <stdio.h>
#include "h24_cgroup_gen.h"
#include "fs/cgroup.c"

static void test_cgroup_longpath (hegel_testcase *tc)
{
  struct cg_table *t = hegel_alloc (tc, sizeof *t);
  const char *subsys = cg_vocab[hegel_draw_int (tc, 0, CG_NVOCAB - 1)];
  size_t maxlen = (size_t) hegel_draw_int (tc, 1, 8192);
  char *buf = hegel_alloc (tc, maxlen);
  char note[128];
  int r, i;
  size_t longest = 0;

  cg_gen (tc, t, CG_MAXPATH);
  for (i = 0; i < t->n; i++)
    if (strlen (t->l[i].path) > longest)
      longest = strlen (t->l[i].path);
  snprintf (note, sizeof note, "lines=%d longest path=%zu subsys=%s maxlen=%zu", t->n, longest,
            subsys, maxlen);
  hegel_note (tc, note);

  free (cached);
  cached = NULL;
  r = cgroupfs_find_mountpoint (buf, maxlen, subsys);
  HEGEL_ASSERT (r == 0 || r == -1, "returned %d", r);
  if (r == 0)
    HEGEL_ASSERT (strlen (buf) < maxlen, "returned a %zu-byte path for maxlen %zu",
                  strlen (buf), maxlen);
}

int main (void)
{
  h24_base_init ();
  return h24_run (test_cgroup_longpath, 300);
}
