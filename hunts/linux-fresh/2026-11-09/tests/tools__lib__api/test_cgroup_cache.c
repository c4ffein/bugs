/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The one-entry cache of cgroupfs_find_mountpoint (tools/lib/api/fs/cgroup.c)
** must be transparent: with /proc/mounts unchanged, a sequence of lookups
** returns, call by call, what an uncached lookup returns.
** Suspects:
**  - a lookup that found nothing caches an empty mountpoint, and the next
**    lookup of the same subsystem hits the cache, sees strlen("") < maxlen
**    and returns 0 with buf = "" (first "not found", then "found ''");
**  - cached->subsys keeps only 31 bytes (strncpy), so after looking up a long
**    name, a lookup of its 31-byte prefix is answered from the cache with the
**    long name's mountpoint.
** Subsystem names come from the vocabulary plus long names sharing a 31-byte
** prefix. */
#include <stdio.h>
#include "h24_cgroup_gen.h"
#include "fs/cgroup.c"

static const char *const long_names[] = {
  "averyveryverylongcgroupsubsysAB",          /* 31 bytes: the prefix */
  "averyveryverylongcgroupsubsysABcpu",       /* 34 bytes */
  "averyveryverylongcgroupsubsysABmemory",    /* 37 bytes */
};

static void test_cgroup_cache (hegel_testcase *tc)
{
  struct cg_table *t = hegel_alloc (tc, sizeof *t);
  int calls = hegel_draw_int (tc, 2, 5);
  int i;
  char note[200];

  cg_gen (tc, t, 30);
  /* sometimes add mounts for the long names so they are findable */
  if (hegel_draw_bool (tc) && t->n < CG_MAXL) {
    int w = hegel_draw_int (tc, 1, 2);
    struct cg_line *L = &t->l[t->n++];
    size_t len = h24_mounts_len, cap = len + 400;
    char *text = hegel_alloc (tc, cap);
    memcpy (text, h24_mounts_buf, len);
    L->type = "cgroup";
    L->path = hegel_alloc (tc, 32);
    snprintf (L->path, 32, "/long/%d", w);
    snprintf (L->opts, sizeof L->opts, "rw,%s", long_names[w]);
    len += (size_t) snprintf (text + len, cap - len, "cgroup %s cgroup %s 0 0\n", L->path,
                              L->opts);
    h24_mounts_buf = text;
    h24_mounts_len = len;
  }
  hegel_note (tc, h24_mounts_len ? h24_mounts_buf : "(empty /proc/mounts)");

  free (cached);
  cached = NULL;
  for (i = 0; i < calls; i++) {
    const char *subsys;
    size_t maxlen = (size_t) hegel_draw_int (tc, 1, 64);
    char *buf = hegel_alloc (tc, maxlen);
    const char *exp;
    int r, exp_r;

    if (hegel_draw_int (tc, 0, 2) == 0)
      subsys = long_names[hegel_draw_int (tc, 0, 2)];
    else
      subsys = cg_vocab[hegel_draw_int (tc, 0, CG_NVOCAB - 1)];
    /* Reference: the same lookup with the cache out of the way (the kernel
    ** code itself, so this test checks only cache transparency). */
    {
      struct cgroupfs_cache_entry *save = cached;
      char *ref = hegel_alloc (tc, maxlen);
      cached = NULL;
      exp_r = cgroupfs_find_mountpoint (ref, maxlen, subsys);
      free (cached);
      cached = save;
      exp = exp_r == 0 ? ref : NULL;
    }
    snprintf (note, sizeof note, "call %d: subsys=%s maxlen=%zu uncached=%d '%s'", i, subsys,
              maxlen, exp_r, exp ? exp : "");
    hegel_note (tc, note);

    r = cgroupfs_find_mountpoint (buf, maxlen, subsys);
    HEGEL_ASSERT (r == exp_r, "call %d (%s): returned %d, uncached lookup gives %d", i, subsys,
                  r, exp_r);
    if (r == 0)
      HEGEL_ASSERT (strcmp (buf, exp) == 0, "call %d (%s): found '%s', uncached gives '%s'", i,
                    subsys, buf, exp);
  }
}

int main (void)
{
  h24_base_init ();
  return h24_run (test_cgroup_cache, 1000);
}
