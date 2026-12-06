/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ntfs/unistr.c  ntfs_nlstoucs(), nls=utf8 path
**            (with fs/nls/nls_base.c utf8s_to_utf16s(), which it calls)
** Property:  for a well-formed UTF-8 name of n UTF-16 units: when
**            n <= @max_name_len the result is n, *@outs holds the UTF-16LE
**            encoding followed by a U+0000, and the buffer is released by
**            the interface the bound implies; when n > @max_name_len the
**            result is -ENAMETOOLONG and nothing stays allocated; when the
**            allocation fails the result is -ENOMEM and nothing stays
**            allocated.
** Contract:  fs/ntfs/unistr.c:215-237 (kernel-doc: "returns the number of
**            Unicode characters written to the output string *@outs (>= 0),
**            not counting the terminating Unicode NULL character", "On
**            error ... the output string is not allocated"); callers
**            fs/ntfs/namei.c:207-218 (bound 255, kmem_cache_free),
**            fs/ntfs/super.c:594-609 (bound FSLABEL_MAX = 256, kvfree),
**            fs/ntfs/reparse.c:925 (bound PATH_MAX).
** Inputs:    a name drawn as Unicode scalar values (every UTF-8 length
**            class and its edges, no U+0000), encoded here; its length sits
**            within 3 units of the bound half of the time, so a surrogate
**            pair can straddle it; the bytes are in a heap block of exactly
**            ins_len bytes with no terminator; bound 255, 256, 4096 or
**            0..24; one case in eight fails the allocation.
** Would catch: the limit off by one in either direction; a surrogate pair
**            split at the limit and accepted; a write past the 514-byte
**            ntfs_name_cache object (ASan) or past the kvmalloc block; a
**            missing terminator (blocks are handed out 0xA5-filled); a leak
**            or a kfree / kmem_cache_free mix-up on the error path (the
**            choice is made twice in the function, at 249 and at 290); a
**            read past ins_len (ASan).
** Artifact risk: the ntfs_name_cache object size is taken from
**            fs/ntfs/super.c:3071 ((NTFS_MAX_NAME_LEN+2) * sizeof(__le16)),
**            which this build does not compile; if that line changes, the
**            ASan verdicts here are about the wrong size.  Bounds below 255
**            are not used by an in-tree caller (same code path as 255). */
#include "common.h"

static void test_nlstoucs_utf8 (hegel_testcase *tc)
{
  int              max_name_len = hunt_draw_max_name_len (tc);
  bool             at_limit = hegel_draw_bool (tc);
  int              want16;
  struct hunt_text t;
  bool             fail;
  char            *ins;
  __le16          *out = NULL;
  int              r;
  char             note[128];

  if (at_limit) {
    want16 = max_name_len + hegel_draw_int (tc, -3, 3);
    if (want16 < 0)
      want16 = 0;
  } else {
    want16 = hegel_draw_int (tc, 0, 12);
  }
  t = hunt_draw_text_units (tc, want16);
  fail = hegel_draw_int (tc, 0, 7) == 7;

  snprintf (note, sizeof note, "max_name_len=%d ins_len=%d utf16_units=%d alloc_fails=%d",
            max_name_len, t.n8, t.n16, (int) fail);
  hegel_note (tc, note);
  hunt_note_units (tc, "expected", t.utf16, (uint32_t) t.n16);

  ins = hunt_exact_copy (t.utf8, (size_t) t.n8);

  HEGEL_ASSERT_EQ (hunt_nlive, 0, "allocations live before the call");
  hunt_alloc_reset (fail ? 0 : -1);
  r = ntfs_nlstoucs (&hunt_vol_utf8, ins, t.n8, &out, max_name_len);
  hunt_alloc_reset (-1);

  if (fail) {
    HEGEL_ASSERT_EQ (r, -ENOMEM, "result when the name buffer cannot be allocated");
    HEGEL_ASSERT_EQ (hunt_nlive, 0, "blocks left after -ENOMEM");
  } else if (t.n16 <= max_name_len) {
    HEGEL_ASSERT_EQ (r, t.n16, "units for a name that fits (limit %d)", max_name_len);
    HEGEL_ASSERT (out != NULL, "*outs not set on success");
    HEGEL_ASSERT_EQ (hunt_nlive, 1, "blocks allocated by one successful call");
    HEGEL_ASSERT_BYTES_EQ (out, t.utf16, (size_t) t.n16 * sizeof (uint16_t), "the UTF-16LE name");
    HEGEL_ASSERT_EQ (out[t.n16], 0, "terminator after %d units", t.n16);
    hunt_free_uname (out, max_name_len);
    HEGEL_ASSERT_EQ (hunt_nlive, 0, "blocks left after the caller's free");
  } else {
    HEGEL_ASSERT_EQ (r, -ENAMETOOLONG, "%d units against a limit of %d", t.n16, max_name_len);
    HEGEL_ASSERT_EQ (hunt_nlive, 0, "blocks left after -ENAMETOOLONG");
  }

  free (ins);
}

int main (void)
{
  hegel_run_test_n (test_nlstoucs_utf8, 2000);
  return 0;
}
