/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Contract of kernfs_path() / kernfs_path_from_node() under truncation.
**
** include/linux/kernfs.h documents kernfs_path(): "Returns the length of the
** full path.  If the full length is equal to or greater than @buflen, @buf
** contains the truncated path with the trailing '\0'.  On error, -errno is
** returned."  So a caller can detect truncation: the answer is either
** negative or >= buflen whenever the path does not fit.  (Callers such as
** kernel/cgroup/cgroup.c test the result against -E2BIG.)
**
** Properties, for a buffer of buflen bytes (exactly sized heap buffer):
**  1. if the full path does not fit (len >= buflen), the return value is
**     < 0 or >= buflen: truncation is detectable;
**  2. with buflen == 0 nothing is written at all (ASan: a write into a
**     0-byte allocation is a heap-buffer-overflow).
** Reading dir.c: the "/.." part uses strscpy (-E2BIG on truncation) but the
** "/name" part uses scnprintf, which returns the bytes actually written, so a
** path truncated inside its names comes back as a short, successful length;
** and buf[0] = '\0' is written before any size check. */

#include "kernfs_gen.h"

static void test_path_truncation (hegel_testcase *tc)
{
  struct kh_tree t;
  static char expect[2 * PATH_MAX];
  int to, from, ret;
  size_t elen, buflen;
  char *buf;
  char note[160];

  kh_begin (tc, &t, 0);
  kh_gen_tree (&t, 16, 10, "abcd", false);
  to = hegel_draw_int (tc, 0, t.n - 1);
  from = hegel_draw_bool (tc) ? -1 : hegel_draw_int (tc, 0, t.n - 1);
  elen = kh_expected_relpath (&t, to, from, expect, sizeof expect);
  buflen = hegel_draw_usize (tc, 0, elen + 2);

  snprintf (note, sizeof note, "to=#%d from=#%d full=\"%s\" (%zu) buflen=%zu", to, from,
            elen < 80 ? expect : "(long)", elen, buflen);
  hegel_note (tc, note);

  buf = malloc (buflen ? buflen : 1);
  if (buflen == 0) {
    /* a 0-byte heap object: ASan flags any write into it */
    free (buf);
    buf = malloc (0);
  }
  ret = kernfs_path_from_node (t.nodes[to].kn, from < 0 ? NULL : t.nodes[from].kn, buf, buflen);
  if (elen >= buflen)
    HEGEL_ASSERT (ret < 0 || (size_t) ret >= buflen,
                  "path of length %zu truncated into %zu bytes, but the return value %d "
                  "looks like success", elen, buflen, ret);
  else
    HEGEL_ASSERT (ret >= 0 && (size_t) ret == elen, "fits, but returned %d", ret);
  free (buf);
  kh_end (&t);
}

int main (void)
{
  hegel_run_test_n (test_path_truncation, 1000);
  return 0;
}
