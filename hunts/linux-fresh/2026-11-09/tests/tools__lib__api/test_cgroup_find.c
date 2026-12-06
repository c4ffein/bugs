/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* cgroupfs_find_mountpoint (tools/lib/api/fs/cgroup.c) against the model in
** h24_cgroup_gen.h, on generated /proc/mounts tables (fopen shim), cache
** cleared before each lookup.
** Property: returns 0 and the model's path when the model finds one that
** fits in maxlen (strlen < maxlen), -1 otherwise; never writes more than
** maxlen bytes into buf (buf is exactly maxlen bytes, ASan-checked).
** Suspect: the v1 check looks only at the FIRST strstr() hit of the subsys
** name in the options and skips the whole line if that hit is not a whole
** token, so "rw,cpuset,cpu" is not recognised as a "cpu" mount (likewise a
** "name=" option containing the name before the real token). */
#include <stdio.h>
#include "h24_cgroup_gen.h"
#include "fs/cgroup.c"

static void test_cgroup_find (hegel_testcase *tc)
{
  struct cg_table *t = hegel_alloc (tc, sizeof *t);
  const char *subsys, *exp;
  size_t maxlen;
  char *buf, note[200];
  int r, exp_r;

  cg_gen (tc, t, 40);
  subsys = cg_vocab[hegel_draw_int (tc, 0, CG_NVOCAB - 1)];
  maxlen = (size_t) hegel_draw_int (tc, 1, 64);
  buf = hegel_alloc (tc, maxlen);
  exp = cg_model (t, subsys);
  exp_r = (exp && strlen (exp) < maxlen) ? 0 : -1;

  hegel_note (tc, h24_mounts_len ? h24_mounts_buf : "(empty /proc/mounts)");
  snprintf (note, sizeof note, "subsys=%s maxlen=%zu model=%s", subsys, maxlen,
            exp ? exp : "(none)");
  hegel_note (tc, note);

  free (cached);
  cached = NULL;
  r = cgroupfs_find_mountpoint (buf, maxlen, subsys);
  HEGEL_ASSERT (r == exp_r, "returned %d, model %d (model path %s)", r, exp_r,
                exp ? exp : "(none)");
  if (r == 0)
    HEGEL_ASSERT (strcmp (buf, exp) == 0, "found '%s', model '%s'", buf, exp);
}

int main (void)
{
  h24_base_init ();
  return h24_run (test_cgroup_find, 2000);
}
