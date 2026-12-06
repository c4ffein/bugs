/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ntfs/unistr.c  ntfs_nlstoucs(), NLS-table path
**            (nls->char2uni of fs/nls/nls_base.c's built-in default table)
** Property:  with the ISO 8859-1 default table (code point of byte b is b;
**            byte 0 does not convert): scanning the name from the left, the
**            first byte that is 0 gives -EILSEQ, the first byte at an index
**            >= @max_name_len gives -ENAMETOOLONG, whichever comes first;
**            otherwise the result is ins_len, *@outs holds one unit per
**            byte followed by a U+0000.  Errors and a failed allocation
**            (-ENOMEM) leave nothing allocated.
** Contract:  fs/ntfs/unistr.c:215-237 (kernel-doc) and 289-303 (which errno
**            for which cause); fs/nls/nls_base.c:526-532 (char2uni: 1 byte
**            per character, -EINVAL for a byte that maps to 0).  This path
**            runs for every mount without nls=utf8; the table is what
**            load_nls_default() returns when no NLS module is loaded
**            (fs/ntfs/super.c:2992).
** Inputs:    names of 0..16 bytes, or within 2..3 of the limit; bytes
**            1..255 from a short repeated pattern, one byte optionally set
**            to 0; heap block of exactly ins_len bytes; limit 255, 256,
**            4096 or 0..24; one case in eight fails the allocation.
** Would catch: `o < max_name_len` off by one (a name of limit + 1 units
**            accepted, or one of exactly the limit refused); the wrong
**            errno when both a bad byte and the limit are in play; a
**            missing terminator (0xA5-filled cache object); a leak or a
**            wrong free on name_err; a read past ins_len (ASan).
** Artifact risk: none known beyond the ntfs_name_cache object size (see
**            test_nlstoucs_utf8.c). */
#include "common.h"

static void test_nlstoucs_latin1 (hegel_testcase *tc)
{
  int      max_name_len = hunt_draw_max_name_len (tc);
  bool     at_limit = hegel_draw_bool (tc);
  int      len, npat, i, want;
  uint8_t  pat[4];
  uint8_t *in;
  bool     fail;
  char    *ins;
  __le16  *out = NULL;
  int      r;
  char     note[128];

  if (at_limit) {
    len = max_name_len + hegel_draw_int (tc, -2, 3);
    if (len < 0)
      len = 0;
  } else {
    len = hegel_draw_int (tc, 0, 16);
  }
  npat = hegel_draw_int (tc, 1, 4);
  for (i = 0; i < npat; i++)
    pat[i] = (uint8_t) hegel_draw_int (tc, 1, 255);
  in = hegel_alloc (tc, (size_t) len + 1);
  for (i = 0; i < len; i++)
    in[i] = pat[i % npat];
  if (len > 0 && hegel_draw_bool (tc))
    in[hegel_draw_int (tc, 0, len - 1)] = 0;
  fail = hegel_draw_int (tc, 0, 7) == 7;

  /* The model: the first byte that cannot be taken decides. */
  want = len;
  for (i = 0; i < len; i++) {
    if (in[i] == 0) {
      want = -EILSEQ;
      break;
    }
    if (i >= max_name_len) {
      want = -ENAMETOOLONG;
      break;
    }
  }

  snprintf (note, sizeof note, "max_name_len=%d ins_len=%d alloc_fails=%d model=%d first=%02x",
            max_name_len, len, (int) fail, want, len ? (unsigned) in[0] : 0u);
  hegel_note (tc, note);

  ins = hunt_exact_copy (in, (size_t) len);

  HEGEL_ASSERT_EQ (hunt_nlive, 0, "allocations live before the call");
  hunt_alloc_reset (fail ? 0 : -1);
  r = ntfs_nlstoucs (&hunt_vol_latin1, ins, len, &out, max_name_len);
  hunt_alloc_reset (-1);

  if (fail) {
    HEGEL_ASSERT_EQ (r, -ENOMEM, "result when the name buffer cannot be allocated");
  } else {
    HEGEL_ASSERT_EQ (r, want, "ins_len=%d limit=%d", len, max_name_len);
    if (r >= 0) {
      HEGEL_ASSERT (out != NULL, "*outs not set on success");
      for (i = 0; i < len; i++)
        HEGEL_ASSERT_EQ (out[i], in[i], "unit %d of the converted name", i);
      HEGEL_ASSERT_EQ (out[len], 0, "terminator after %d units", len);
      hunt_free_uname (out, max_name_len);
    }
  }
  HEGEL_ASSERT_EQ (hunt_nlive, 0, "blocks left allocated at the end");

  free (ins);
}

int main (void)
{
  hegel_run_test_n (test_nlstoucs_latin1, 2000);
  return 0;
}
