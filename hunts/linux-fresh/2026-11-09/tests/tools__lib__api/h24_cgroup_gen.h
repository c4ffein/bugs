/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Generator of /proc/mounts tables with cgroup v1 / v2 lines, and the model
** of cgroupfs_find_mountpoint's documented behaviour: "inspect every cgroupfs
** mount point to find one that has the given subsystem.  If we found v1, just
** use it.  If not we can use v2 path as a fallback."  A v1 mount "has" a
** subsystem when it is one of the comma-separated tokens of its options.
** The v2 fallback is the last cgroup2 line seen before the scan stopped. */
#ifndef H24_CGROUP_GEN_H
#define H24_CGROUP_GEN_H

#include "h24_util.h"
#include "h24_mounts.h"

#define CG_MAXL 12
#define CG_MAXPATH 6000

static const char *const cg_vocab[] = {
  "cpu", "cpuset", "cpuacct", "memory", "net_cls", "net_prio", "pids",
  "blkio", "freezer", "perf_event", "nosuid", "relatime",
};
#define CG_NVOCAB ((int) (sizeof cg_vocab / sizeof cg_vocab[0]))

static const char *const cg_types[] = { "cgroup", "cgroup", "cgroup2", "tmpfs", "proc" };
static const char *const cg_devs[] = { "cgroup", "none", "cgroup2", "tmpfs", "/dev/sda1" };

struct cg_line {
  const char *type;
  char *path;
  char opts[256];
};

struct cg_table {
  int n;
  struct cg_line l[CG_MAXL];
};

/* Draw a table into t and publish its text as the fake /proc/mounts. */
static void cg_gen (hegel_testcase *tc, struct cg_table *t, int max_path)
{
  static const char pch[] = "abcdefghijklmnopqrstuvwxyz0123456789_,.-/";
  size_t cap = 64, len = 0;
  char *text;
  int i, j;

  t->n = hegel_draw_int (tc, 0, CG_MAXL);
  for (i = 0; i < t->n; i++)
    cap += (size_t) max_path + 2 + 300 + 32;
  text = hegel_alloc (tc, cap);

  hegel_start_span (tc, HEGEL_SPAN_LIST);
  for (i = 0; i < t->n; i++) {
    struct cg_line *L = &t->l[i];
    const char *dev;
    int plen, k, ol = 0;

    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    dev = cg_devs[hegel_draw_int (tc, 0, 4)];
    L->type = cg_types[hegel_draw_int (tc, 0, 4)];
    L->path = hegel_alloc (tc, (size_t) max_path + 2);
    /* one bytes draw for the whole path (cheap even at 6000 bytes) */
    plen = hegel_draw_bytes (tc, 0, max_path, (uint8_t *) L->path + 1, max_path);
    L->path[0] = '/';
    for (j = 0; j < plen; j++)
      L->path[1 + j] = pch[(unsigned char) L->path[1 + j] % (sizeof pch - 1)];
    L->path[1 + plen] = '\0';

    ol += snprintf (L->opts + ol, sizeof L->opts - ol, "rw");
    k = hegel_draw_int (tc, 0, 5);
    for (j = 0; j < k; j++)
      ol += snprintf (L->opts + ol, sizeof L->opts - ol, ",%s",
                      cg_vocab[hegel_draw_int (tc, 0, CG_NVOCAB - 1)]);
    if (hegel_draw_int (tc, 0, 3) == 0)
      ol += snprintf (L->opts + ol, sizeof L->opts - ol, ",name=%s",
                      cg_vocab[hegel_draw_int (tc, 0, CG_NVOCAB - 1)]);

    len += (size_t) snprintf (text + len, cap - len, "%s %s %s %s 0 0\n", dev, L->path,
                              L->type, L->opts);
    hegel_stop_span (tc, 0);
  }
  hegel_stop_span (tc, 0);
  h24_mounts_buf = text;
  h24_mounts_len = len;
}

static int cg_has_token (const char *opts, const char *tok)
{
  size_t tl = strlen (tok);
  const char *p = opts;
  for (;;) {
    const char *c = strchr (p, ',');
    size_t l = c ? (size_t) (c - p) : strlen (p);
    if (l == tl && memcmp (p, tok, tl) == 0)
      return 1;
    if (!c)
      return 0;
    p = c + 1;
  }
}

/* Model: the path the lookup should find, or NULL. */
static const char *cg_model (const struct cg_table *t, const char *subsys)
{
  const char *v2 = NULL;
  for (int i = 0; i < t->n; i++) {
    const struct cg_line *L = &t->l[i];
    if (strcmp (L->type, "cgroup2") == 0) {
      v2 = L->path;
      continue;
    }
    if (strcmp (L->type, "cgroup") == 0 && cg_has_token (L->opts, subsys))
      return L->path;
  }
  return v2;
}

#endif /* H24_CGROUP_GEN_H */
