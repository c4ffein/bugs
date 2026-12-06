/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ntfs/unistr.c  ntfs_ucstonls(), nls=utf8 path, caller's
**            buffer (*@outs not NULL)
** Property:  with a buffer of @outs_len bytes, a well-formed name either
**            converts completely (its UTF-8 and the terminator fit:
**            bytes + 1 <= @outs_len) or the call fails with -ENAMETOOLONG.
**            A success never carries a shortened name.
** Contract:  fs/ntfs/unistr.c:311 and 321-327 (the result is "the number of
**            bytes written", errors are negative); the path's own check,
**            `if (o >= ns_len)` -> -ENAMETOOLONG (356-358), is there to
**            refuse a name that does not fit.  readdir relies on a
**            positive result being the whole name: dir.c:628-657 hands
**            it to dir_emit().
** Inputs:    @outs_len 1..16, the buffer a heap block of exactly that
**            size; a name drawn as 0..8-unit text of scalar values (all
**            UTF-8 lengths), heap block of exactly ins_len units.
** Would catch: a name cut at a character boundary and returned as a
**            success, when the character that does not fit needs more
**            bytes than are left but the buffer is not yet full.
** Expected:  red?  Reading the source: utf16s_to_utf8s() stops "once a
**            character does not fit anymore" (nls_base.c:226-231) and
**            returns the bytes written so far; when that count is below
**            ns_len the check at unistr.c:356 does not fire and the cut
**            name is terminated and returned.  Minimal counterexample
**            expected: @outs_len = 1 and the single character U+0080 (two
**            bytes): result 0 and an empty string instead of
**            -ENAMETOOLONG.
** Artifact risk: NOT reachable from the tree as it stands.  The only
**            caller with its own buffer is readdir (dir.c:628): 1531 bytes
**            for at most 255 units, which UTF-8 cannot fill (3 bytes per
**            unit at most).  A red here is a defect of the function
**            against its documented parameter, not a live truncation. */
#include "common.h"

static void test_ucstonls_buffer_utf8 (hegel_testcase *tc)
{
  int              outs_len = hegel_draw_int (tc, 1, 16);
  int              want16 = hegel_draw_int (tc, 0, 8);
  struct hunt_text t = hunt_draw_text_units (tc, want16);
  int              r;
  __le16          *ins;
  unsigned char   *buf, *out;
  char             note[96];

  snprintf (note, sizeof note, "outs_len=%d ins_len=%d utf8_bytes=%d", outs_len, t.n16, t.n8);
  hegel_note (tc, note);
  hunt_note_units (tc, "name", t.utf16, (uint32_t) t.n16);

  ins = hunt_exact_copy (t.utf16, (size_t) t.n16 * sizeof (uint16_t));
  buf = malloc ((size_t) outs_len);
  if (!buf)
    hegel_health_fail ("host malloc failed");
  memset (buf, 0xA5, (size_t) outs_len);
  out = buf;

  HEGEL_ASSERT_EQ (hunt_nlive, 0, "allocations live before the call");
  hunt_alloc_reset (-1);
  r = ntfs_ucstonls (&hunt_vol_utf8, ins, t.n16, &out, outs_len);

  if (t.n8 < outs_len) {
    HEGEL_ASSERT_EQ (r, t.n8, "bytes for a name that fits in %d", outs_len);
    HEGEL_ASSERT_BYTES_EQ (buf, t.utf8, (size_t) t.n8, "the UTF-8 name");
    HEGEL_ASSERT_EQ (buf[t.n8], 0, "terminator after %d bytes", t.n8);
  } else {
    HEGEL_ASSERT_EQ (r, -ENAMETOOLONG,
                     "%d bytes and a terminator do not fit in %d", t.n8, outs_len);
  }
  HEGEL_ASSERT (out == buf, "*outs changed although the caller supplied the buffer");
  HEGEL_ASSERT_EQ (hunt_nlive, 0, "blocks allocated although the caller supplied the buffer");

  free (buf);
  free (ins);
}

int main (void)
{
  hegel_run_test_n (test_ucstonls_buffer_utf8, 1000);
  return 0;
}
