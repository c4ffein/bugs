/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Mount-point discovery of tools/lib/api/fs/fs.c (static helpers reached by
** #include-ing fs.c; /proc/mounts redirected by the fopen shim):
**  - fs__read_mounts(fs) on a generated table returns true and the mount
**    point of the FIRST line whose type equals fs->name, false when none;
**  - fs__init_once with "<NAME>_PATH" set takes that path verbatim;
**  - mount_overload returns $PERF_<NAME>_ENVIRONMENT when set.
** Paths are usually short; one draw in eight makes one path 4090..4200
** bytes, longer than the %4096s field: the parse must not lose track of
** the following lines (the whole-line structure is what /proc/mounts
** guarantees, the 4096 limit is not). */
#include <stdio.h>
#include "h24_util.h"
#include "h24_mounts.h"
#include "fs/fs.c"

#define MAXL 10

static const char *const types[] = {
  "sysfs", "proc", "hugetlbfs", "bpf", "tmpfs", "debugfs", "tracefs", "hugetlbfsx", "cgroup2",
};
#define NTYPES ((int) (sizeof types / sizeof types[0]))

static void test_fs_mounts (hegel_testcase *tc)
{
  static const char pch[] = "abcdefghijklmnopqrstuvwxyz0123456789_,.-/";
  struct fs *const all[] = { &fs__hugetlbfs, &fs__bpf_fs, &fs__tracefs, &fs__debugfs };
  struct fs *fs = all[hegel_draw_int (tc, 0, 3)];
  int mode = hegel_draw_int (tc, 0, 2); /* 0 read_mounts, 1 env override, 2 mount_overload */
  char note[160];

  free (fs->path);
  fs->path = NULL;

  if (mode == 0) {
    int n = hegel_draw_int (tc, 0, MAXL), i, j;
    size_t cap = (size_t) n * 4400 + 16, len = 0;
    char *text = hegel_alloc (tc, cap);
    const char *exp = NULL;
    bool r;

    hegel_start_span (tc, HEGEL_SPAN_LIST);
    for (i = 0; i < n; i++) {
      int maxp = hegel_draw_int (tc, 0, 7) == 0 ? 4200 : 60;
      int minp = maxp == 4200 ? 4090 : 0;
      char *p = hegel_alloc (tc, (size_t) maxp + 2);
      const char *type;
      int pl;
      hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
      type = types[hegel_draw_int (tc, 0, NTYPES - 1)];
      pl = hegel_draw_bytes (tc, minp, maxp, (uint8_t *) p + 1, maxp);
      p[0] = '/';
      for (j = 0; j < pl; j++)
        p[1 + j] = pch[(unsigned char) p[1 + j] % (sizeof pch - 1)];
      p[1 + pl] = '\0';
      len += (size_t) snprintf (text + len, cap - len, "none %s %s rw,relatime 0 0\n", p, type);
      if (!exp && strcmp (type, fs->name) == 0)
        exp = p;
      hegel_stop_span (tc, 0);
    }
    hegel_stop_span (tc, 0);
    h24_mounts_buf = text;
    h24_mounts_len = len;
    snprintf (note, sizeof note, "read_mounts fs=%s lines=%d expect=%.60s%s", fs->name, n,
              exp ? exp : "(none)", exp && strlen (exp) > 60 ? "..." : "");
    hegel_note (tc, note);

    r = fs__read_mounts (fs);
    HEGEL_ASSERT (r == (exp != NULL), "fs__read_mounts returned %d, model %s", r,
                  exp ? "found" : "none");
    if (exp)
      HEGEL_ASSERT (fs->path && strcmp (fs->path, exp) == 0,
                    "path '%.60s' (len %zu), model len %zu", fs->path ? fs->path : "(null)",
                    fs->path ? strlen (fs->path) : 0, strlen (exp));
  } else {
    char val[80], var[64], up[32];
    size_t k;
    int vl = hegel_draw_int (tc, 1, 70), i;
    for (i = 0; i < vl; i++)
      val[i] = pch[hegel_draw_int (tc, 0, (int) sizeof pch - 2)];
    val[vl] = '\0';
    for (k = 0; fs->name[k] && k < sizeof up - 1; k++)
      up[k] = (char) toupper ((unsigned char) fs->name[k]);
    up[k] = '\0';
    if (mode == 1)
      snprintf (var, sizeof var, "%s_PATH", up);
    else
      snprintf (var, sizeof var, "PERF_%s_ENVIRONMENT", up);
    setenv (var, val, 1);
    snprintf (note, sizeof note, "mode=%d %s=%s", mode, var, val);
    hegel_note (tc, note);
    if (mode == 1) {
      h24_mounts_len = 0;
      fs__init_once (fs);
      HEGEL_ASSERT (fs->path && strcmp (fs->path, val) == 0, "%s ignored: path '%s'", var,
                    fs->path ? fs->path : "(null)");
    } else {
      const char *m = mount_overload (fs);
      HEGEL_ASSERT (m && strcmp (m, val) == 0, "%s ignored: '%s'", var, m ? m : "(null)");
    }
    unsetenv (var);
  }
}

int main (void)
{
  h24_base_init ();
  return h24_run (test_fs_mounts, 1000);
}
