/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* kernfs_path_from_node / kernfs_path / kernfs_name (fs/kernfs/dir.c).
**
** On a random hierarchy (live and removed nodes), for random (to, from):
**  - with a buffer big enough, the result is exactly the documented relative
**    path ("/" when equal, "/.." per level up to the common ancestor, then
**    "/name" per level down) and the return value is its length;
**  - with any buffer size >= 1 (exactly sized heap buffer, so ASan sees any
**    write past it), the buffer is NUL-terminated inside buflen and holds a
**    prefix of the full path; a non-negative return is strlen(buf);
**  - kernfs_name copies the node's name ("/" for the root) with strscpy
**    semantics;
**  - kernfs_get_parent returns the model parent with a reference;
**  - pr_cont_kernfs_path / pr_cont_kernfs_name run without faulting.
** The return value under truncation is checked separately
** (test_kernfs_path_truncation.c). */

#include "kernfs_gen.h"

static void test_path_from_node (hegel_testcase *tc)
{
  struct kh_tree t;
  int rounds, r;
  static char expect[2 * PATH_MAX], full[PATH_MAX + 64];

  kh_begin (tc, &t, 0);
  kshim_hash_mode = hegel_draw_int (tc, 0, 3);
  kh_gen_tree (&t, 24, 14, "abcxyz", true);

  rounds = hegel_draw_int (tc, 1, 6);
  for (r = 0; r < rounds; r++) {
    int to = hegel_draw_int (tc, 0, t.n - 1);
    int from = hegel_draw_bool (tc) ? -1 : hegel_draw_int (tc, 0, t.n - 1);
    size_t elen = kh_expected_relpath (&t, to, from, expect, sizeof expect);
    struct kernfs_node *kfrom = from < 0 ? NULL : t.nodes[from].kn;
    int ret;
    size_t buflen;
    char *buf;
    char note[128];

    snprintf (note, sizeof note, "kernfs_path_from_node(to=#%d, from=#%d), expect \"%s\"",
              to, from, elen < 100 ? expect : "(long)");
    hegel_note (tc, note);

    /* big enough */
    memset (full, 0x55, sizeof full);
    ret = kernfs_path_from_node (t.nodes[to].kn, kfrom, full, sizeof full);
    HEGEL_ASSERT (ret >= 0 && (size_t) ret == elen && strcmp (full, expect) == 0,
                  "full buffer: ret=%d \"%s\", expected %zu \"%s\"", ret, full, elen, expect);
    if (from < 0) {
      char abs[PATH_MAX + 64];
      int aret = kernfs_path (t.nodes[to].kn, abs, sizeof abs);
      HEGEL_ASSERT (aret == ret && strcmp (abs, full) == 0,
                    "kernfs_path differs from kernfs_path_from_node(.., NULL)");
    }

    /* any size >= 1 */
    buflen = hegel_draw_usize (tc, 1, elen + 3);
    buf = malloc (buflen);
    memset (buf, 0x55, buflen);
    ret = kernfs_path_from_node (t.nodes[to].kn, kfrom, buf, buflen);
    HEGEL_ASSERT (strnlen (buf, buflen) < buflen,
                  "buflen %zu: result not NUL-terminated inside the buffer", buflen);
    HEGEL_ASSERT (strncmp (buf, expect, strlen (buf)) == 0,
                  "buflen %zu: \"%s\" is not a prefix of \"%s\"", buflen, buf, expect);
    if (elen < buflen)
      HEGEL_ASSERT (ret >= 0 && (size_t) ret == elen && strcmp (buf, expect) == 0,
                    "buflen %zu fits %zu: ret=%d \"%s\"", buflen, elen, ret, buf);
    if (ret >= 0 && elen < buflen)
      HEGEL_ASSERT ((size_t) ret == strlen (buf), "ret %d but strlen %zu", ret, strlen (buf));
    free (buf);

    /* kernfs_name */
    {
      const char *nm = to == 0 ? "/" : t.nodes[to].name;
      size_t nlen = strlen (nm);
      size_t nb = hegel_draw_usize (tc, 1, nlen + 2);
      char *nbuf = malloc (nb);
      int nret = kernfs_name (t.nodes[to].kn, nbuf, nb);
      if (nlen < nb)
        HEGEL_ASSERT (nret == (int) nlen && strcmp (nbuf, nm) == 0,
                      "kernfs_name(#%d, %zu) = %d \"%s\", expected \"%s\"", to, nb, nret,
                      nbuf, nm);
      else
        HEGEL_ASSERT (nret == -E2BIG && strlen (nbuf) == nb - 1 && strncmp (nbuf, nm, nb - 1) == 0,
                      "kernfs_name(#%d, %zu) truncation: ret %d \"%s\"", to, nb, nret, nbuf);
      free (nbuf);
    }

    /* kernfs_get_parent */
    {
      struct kernfs_node *p = kernfs_get_parent (t.nodes[to].kn);
      int want = t.nodes[to].parent;
      HEGEL_ASSERT (p == (want < 0 ? NULL : t.nodes[want].kn),
                    "kernfs_get_parent(#%d) is #%d, model #%d", to, kh_index_of (&t, p), want);
      kernfs_put (p);
    }

    pr_cont_kernfs_path (t.nodes[to].kn);
    pr_cont_kernfs_name (t.nodes[to].kn);
  }
  kh_check (&t);
  kh_end (&t);
}

int main (void)
{
  hegel_run_test_n (test_path_from_node, 1500);
  return 0;
}
