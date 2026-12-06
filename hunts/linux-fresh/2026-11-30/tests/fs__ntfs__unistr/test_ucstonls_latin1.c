/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ntfs/unistr.c  ntfs_ucstonls(), NLS-table path
**            (nls->uni2char of fs/nls/nls_base.c's built-in default table)
** Property:  with the ISO 8859-1 default table (U+0001..U+00FF convert to
**            one byte each, nothing else converts): a name made only of
**            those gives ins_len, one byte per unit, then a NUL; a name
**            with any other unit gives -EILSEQ.  In the allocating mode the
**            block belongs to the caller on success and is gone on error
**            (-EILSEQ, and -ENOMEM when the allocation fails); in readdir's
**            mode the caller's buffer is never freed or replaced and
**            nothing is allocated.
** Contract:  fs/ntfs/unistr.c:306-329 (kernel-doc: "On error ... the output
**            string is not allocated") and 394-402 (-EILSEQ for a name that
**            cannot be converted); fs/nls/nls_base.c:509-524 (uni2char).
**            Callers: fs/ntfs/dir.c:628-636 (readdir skips a name on a
**            result <= 0), namei.c:273 and 318, attrib.c:1025.
** Inputs:    names of 0..24 or 250..255 units from a short repeated pattern
**            of U+0001..U+00FF, with one unit optionally replaced by U+0000
**            or by something above U+00FF; heap block of exactly ins_len
**            units; allocating mode (one case in eight fails the
**            allocation) or readdir's 1531-byte buffer.
** Would catch: the caller's buffer passed to kfree on the error path (the
**            `ns != *outs` test at 398 reversed); a leak of the allocated
**            string on -EILSEQ; a missing terminator (0xA5-filled blocks);
**            a result that counts the terminator; the allocation sized
**            without the + 1 (ASan).
** Artifact risk: none known.  The growth loop at unistr.c:372-383 is not
**            reached: no table fills ins_len * NLS_MAX_CHARSET_SIZE bytes. */
#include "common.h"

#define READDIR_BUF_SIZE (NTFS_MAX_NAME_LEN * NLS_MAX_CHARSET_SIZE + 1)

static void test_ucstonls_latin1 (hegel_testcase *tc)
{
  int            len = hegel_draw_bool (tc) ? hegel_draw_int (tc, 250, 255)
                                            : hegel_draw_int (tc, 0, 24);
  int            npat = hegel_draw_int (tc, 1, 4);
  uint16_t       pat[4];
  uint16_t      *u = hegel_alloc (tc, ((size_t) len + 1) * sizeof (uint16_t));
  bool           bad = false;
  bool           readdir_mode, fail;
  int            i, r;
  __le16        *ins;
  unsigned char *buf = NULL, *out = NULL;
  int            outs_len = 0;
  char           note[128];

  for (i = 0; i < npat; i++)
    pat[i] = (uint16_t) hegel_draw_int (tc, 0x01, 0xff);
  for (i = 0; i < len; i++)
    u[i] = pat[i % npat];
  if (len > 0 && hegel_draw_bool (tc)) {
    int at = hegel_draw_int (tc, 0, len - 1);

    u[at] = hegel_draw_bool (tc) ? 0 : (uint16_t) hegel_draw_int (tc, 0x100, 0xffff);
    bad = true;
  }
  readdir_mode = hegel_draw_bool (tc);
  fail = !readdir_mode && hegel_draw_int (tc, 0, 7) == 7;

  snprintf (note, sizeof note, "ins_len=%d convertible=%d readdir_mode=%d alloc_fails=%d",
            len, (int) !bad, (int) readdir_mode, (int) fail);
  hegel_note (tc, note);
  hunt_note_units (tc, "name", u, (uint32_t) len);

  ins = hunt_exact_copy (u, (size_t) len * sizeof (uint16_t));
  if (readdir_mode) {
    buf = malloc (READDIR_BUF_SIZE);
    if (!buf)
      hegel_health_fail ("host malloc failed");
    memset (buf, 0xA5, READDIR_BUF_SIZE);
    out = buf;
    outs_len = READDIR_BUF_SIZE;
  }

  HEGEL_ASSERT_EQ (hunt_nlive, 0, "allocations live before the call");
  hunt_alloc_reset (fail ? 0 : -1);
  r = ntfs_ucstonls (&hunt_vol_latin1, ins, len, &out, outs_len);
  hunt_alloc_reset (-1);

  if (fail) {
    HEGEL_ASSERT_EQ (r, -ENOMEM, "result when the output string cannot be allocated");
    HEGEL_ASSERT_EQ (hunt_nlive, 0, "blocks left after -ENOMEM");
  } else if (bad) {
    HEGEL_ASSERT_EQ (r, -EILSEQ, "a name with a unit the table cannot convert");
    HEGEL_ASSERT_EQ (hunt_nlive, 0, "blocks left after -EILSEQ");
  } else {
    HEGEL_ASSERT_EQ (r, len, "bytes for %d convertible units", len);
    HEGEL_ASSERT (out != NULL, "*outs is NULL after a successful conversion");
    for (i = 0; i < len; i++)
      HEGEL_ASSERT_EQ (out[i], u[i], "byte %d of the converted name", i);
    HEGEL_ASSERT_EQ (out[len], 0, "terminator after %d bytes", len);
    if (readdir_mode) {
      HEGEL_ASSERT (out == buf, "*outs changed although the caller supplied the buffer");
      HEGEL_ASSERT_EQ (hunt_nlive, 0, "blocks allocated although the caller supplied the buffer");
    } else {
      HEGEL_ASSERT_EQ (hunt_nlive, 1, "blocks allocated by one conversion");
      kfree (out);
      HEGEL_ASSERT_EQ (hunt_nlive, 0, "blocks left after kfree of the name");
    }
  }

  free (buf);
  free (ins);
}

int main (void)
{
  hegel_run_test_n (test_ucstonls_latin1, 2000);
  return 0;
}
