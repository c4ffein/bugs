/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/string.c  strnstr(), on a length-limited buffer that holds
**            no NUL (the reading of its contract every caller agrees on)
** Property:  for s1 pointing at len bytes without a NUL among them (and no
**            terminator after them), strnstr (s1, s2, len) returns the first
**            position p with p + strlen (s2) <= s1 + len where s2 occurs, s1
**            when s2 is empty, NULL otherwise — and reads nothing at or
**            after s1 + len (ASan, exact-size buffer)
** Contract:  lib/string.c:753 kernel-doc ("Find the first substring in a
**            length-limited string", "@len: the maximum number of characters
**            to search").  Callers search buffers that are not C strings:
**            drivers/net/wireless/broadcom/brcm80211/brcmfmac/firmware.c:482
**            (firmware data, data_len), fs/proc/vmcore.c:1719 (ELF notes),
**            drivers/net/ethernet/ibm/ibmvnic.c:5336 (VPD buffer, then
**            `substr + 2 < buff + len` is trusted)
** Inputs:    0..40 non-NUL bytes, mostly over a two-letter alphabet; len the
**            whole buffer or any shorter prefix; s2 a piece of the buffer
**            (sometimes with its last character changed) or 0..12 fresh
**            characters, so also longer than 8 (memcmp's word loop) and
**            longer than len
** Would catch: a match that ends past s1 + len reported; the last possible
**            position (p + strlen (s2) == s1 + len) skipped; memcmp called
**            with fewer than strlen (s2) bytes left
** Artifact risk: none known.  The other reading of the contract (s1 is a C
**            string shorter than len) is test_strnstr_nul.c */
#include "common.h"

static void prop_strnstr_buffer (hegel_testcase *tc)
{
  size_t   n = hunt_draw_len (tc, 40);
  bool     two_letters = hegel_draw_int (tc, 0, 3) != 0;
  hunt_buf hay = hunt_buf_new (n, hunt_draw_off (tc));
  char *   tmp = hegel_alloc (tc, 64);
  size_t   nl, len;
  long     want, got;
  char *   r;
  char     note[120];

  if (two_letters)
    hunt_draw_ab (tc, hay.p, n);
  else
    hunt_draw_chars (tc, hay.p, n, true);

  if (hegel_draw_bool (tc)) {
    /* a piece of the buffer */
    size_t start = hegel_draw_usize (tc, 0, n);
    nl = hegel_draw_usize (tc, 0, n - start);
    for (size_t i = 0; i < nl; i++)
      tmp[i] = hay.p[start + i];
    if (nl > 0 && hegel_draw_bool (tc))
      tmp[nl - 1] = two_letters ? (hegel_draw_bool (tc) ? 'b' : 'a')
                                : (char) hunt_draw_char (tc, true);
  } else {
    nl = (size_t) hegel_draw_int (tc, 0, 12);
    if (two_letters)
      hunt_draw_ab (tc, tmp, nl);
    else
      hunt_draw_chars (tc, tmp, nl, true);
  }
  hunt_buf needle = hunt_cstr_copy (tc, tmp, nl);
  len = hegel_draw_bool (tc) ? n : hegel_draw_usize (tc, 0, n);

  want = hunt_find (hay.p, len, needle.p, nl);
  snprintf (note, sizeof (note),
            "buffer of %zu bytes, len=%zu, strlen (s2)=%zu, first occurrence at %ld",
            n, len, nl, want);
  hegel_note (tc, note);

  r = k_strnstr (hay.p, needle.p, len);
  got = r ? (long) (r - hay.p) : -1;
  HEGEL_ASSERT (got == want,
                "strnstr returned offset %ld, want %ld (-1: NULL); len=%zu strlen (s2)=%zu",
                got, want, len, nl);

  hunt_buf_free (&hay);
  hunt_buf_free (&needle);
}

int main (void)
{
  hegel_run_test_n (prop_strnstr_buffer, 3000);
  return 0;
}
