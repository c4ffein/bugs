/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/string.c  memcmp(), bcmp()  — the generic memcmp is the one
**            x86-64 uses (arch/x86/include/asm/string_64.h declares memcmp
**            without __HAVE_ARCH_MEMCMP); compiled with
**            CONFIG_HAVE_EFFICIENT_UNALIGNED_ACCESS, so with the word loop
** Property:  memcmp (a, b, n) is negative, zero or positive as the first
**            differing byte of a is below, equal to (none differs) or above
**            that of b, bytes compared as unsigned char; memcmp (b, a, n) has
**            the opposite sign; bcmp (a, b, n) == 0 iff no byte differs.
**            Neither reads a[n] or b[n] (ASan, exact-size buffers)
** Contract:  lib/string.c:648 kernel-doc ("Compare two areas of memory"), the
**            C standard's memcmp that callers assume: fs/btrfs/relocation.c:1073
**            and fs/btrfs/extent_io.c:4527 return its value as an ordering;
**            lib/string.c:684 for bcmp ("returns 0 if and only if the buffers
**            have identical contents")
** Inputs:    n 0..72 (edges around 8 and 16), a arbitrary bytes, b a copy of
**            a with 0..2 bytes replaced (so equal buffers and a difference
**            deep inside a word-compared prefix are both common), every
**            alignment of both pointers
** Would catch: the byte loop resuming at the wrong place after the word loop
**            stops on a differing word; a sign taken from signed chars or
**            from a whole-word (little-endian) comparison; a word read when
**            fewer than 8 bytes remain
** Artifact risk: none known.  memcmp is reached through hunt_kmemcmp (see
**            common.h: the kernel's definition gets the symbol k_memcmp) and
**            the oracle is a byte loop, never libc's memcmp */
#include "common.h"

static void prop_memcmp (hegel_testcase *tc)
{
  size_t   n = hunt_draw_len (tc, 72);
  hunt_buf a = hunt_buf_new (n, hunt_draw_off (tc));
  hunt_buf b = hunt_buf_new (n, hunt_draw_off (tc));
  int      nmut, want, got;
  long     d;
  char     note[120];

  hunt_draw_raw (tc, a.p, n);
  for (size_t i = 0; i < n; i++)
    b.p[i] = a.p[i];
  nmut = n > 0 ? hegel_draw_int (tc, 0, 2) : 0;
  for (int m = 0; m < nmut; m++) {
    size_t pos = hegel_draw_usize (tc, 0, n - 1);
    b.p[pos] = (char) hegel_draw_int (tc, 0, 255);
  }

  d = hunt_first_diff (a.p, b.p, n);
  want = d < 0 ? 0 : ((unsigned char) a.p[d] < (unsigned char) b.p[d] ? -1 : 1);

  snprintf (note, sizeof (note), "memcmp: n=%zu first difference at %ld, a%%8=%u b%%8=%u",
            n, d, (unsigned) ((uintptr_t) a.p & 7), (unsigned) ((uintptr_t) b.p & 7));
  hegel_note (tc, note);

  got = hunt_kmemcmp (a.p, b.p, n);
  HEGEL_ASSERT (hunt_sign (got) == want,
                "memcmp (a, b, %zu) = %d, want sign %d (first difference at %ld)",
                n, got, want, d);

  got = hunt_kmemcmp (b.p, a.p, n);
  HEGEL_ASSERT (hunt_sign (got) == -want,
                "memcmp (b, a, %zu) = %d, want sign %d (first difference at %ld)",
                n, got, -want, d);

  got = k_bcmp (a.p, b.p, n);
  HEGEL_ASSERT ((got == 0) == (want == 0),
                "bcmp (a, b, %zu) = %d but the buffers %s (first difference at %ld)",
                n, got, want == 0 ? "are identical" : "differ", d);

  hunt_buf_free (&a);
  hunt_buf_free (&b);
}

int main (void)
{
  hegel_run_test_n (prop_memcmp, 3000);
  return 0;
}
