/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ntfs/unistr.c  ntfs_ucstonls(), nls=utf8 path
**            (with fs/nls/nls_base.c utf16s_to_utf8s(), which it calls)
** Property:  (well_formed) a well-formed UTF-16LE name of 1..255 units
**            converts to exactly its UTF-8 encoding: the result is the byte
**            count, the bytes match, a NUL follows them.  In the allocating
**            mode (*@outs NULL, @outs_len ignored whatever its value) the
**            block is the caller's to kfree and a failed allocation gives
**            -ENOMEM; in readdir's mode (caller's buffer of
**            NTFS_MAX_NAME_LEN * NLS_MAX_CHARSET_SIZE + 1 bytes) *@outs is
**            left alone and nothing is allocated.
**            (ill_formed) for any units at all, the allocating mode gives
**            the UTF-8 of the name up to its first U+0000 with unpaired
**            surrogates left out, NUL-terminated, result = byte count.
** Contract:  fs/ntfs/unistr.c:306-329 (kernel-doc: "If *@outs is NULL, this
**            function allocates the string ... In this case @outs_len is
**            ignored and can be 0", "returns the number of bytes written
**            ... not counting the terminating NULL byte");
**            fs/nls/nls_base.c:189-243 ("Ignore character and move on" for
**            an unpaired surrogate).  Callers: fs/ntfs/dir.c:628 (readdir,
**            caller's buffer), namei.c:273, attrib.c:1025, reparse.c:73,
**            super.c:1817 (allocating; the last passes a non-zero
**            @outs_len with a NULL *@outs).
** Inputs:    names drawn as scalar values and encoded here (well_formed),
**            in heap blocks of exactly ins_len units with no terminator;
**            1..24 units from {ASCII, high surrogate, low surrogate, any,
**            U+0000} (ill_formed).  The names are on-disk data: directory
**            index keys, attribute names, reparse targets, the volume
**            label.
** Would catch: a surrogate pair written as two 3-byte sequences (CESU-8);
**            a missing or misplaced terminator (kmalloc memory is
**            0xA5-filled); @outs_len consulted in the allocating mode; the
**            caller's buffer freed or replaced; a leak after -ENOMEM; a
**            read past ins_len when the name ends in a high surrogate
**            (ASan).
** Artifact risk: none known.  The empty name is left to
**            test_ucstonls_ascii_paths.c. */
#include "common.h"

#define READDIR_BUF_SIZE (NTFS_MAX_NAME_LEN * NLS_MAX_CHARSET_SIZE + 1)

static void test_well_formed (hegel_testcase *tc)
{
  int              want16 = hegel_draw_bool (tc) ? hegel_draw_int (tc, 250, 255)
                                                 : hegel_draw_int (tc, 1, 24);
  struct hunt_text t = hunt_draw_text_units (tc, want16);
  bool             readdir_mode = hegel_draw_bool (tc);
  int              outs_len = hegel_draw_int (tc, 0, 4096);
  bool             fail = hegel_draw_int (tc, 0, 7) == 7;
  __le16          *ins;
  unsigned char   *buf = NULL, *out = NULL;
  int              r;
  char             note[128];

  /* 1..255 units: an on-disk name length that is not zero */
  hegel_assume (tc, t.n16 >= 1 && t.n16 <= NTFS_MAX_NAME_LEN);

  snprintf (note, sizeof note, "ins_len=%d utf8_bytes=%d readdir_mode=%d outs_len=%d alloc_fails=%d",
            t.n16, t.n8, (int) readdir_mode, outs_len, (int) fail);
  hegel_note (tc, note);
  hunt_note_units (tc, "name", t.utf16, (uint32_t) t.n16);

  ins = hunt_exact_copy (t.utf16, (size_t) t.n16 * sizeof (uint16_t));
  if (readdir_mode) {
    buf = malloc (READDIR_BUF_SIZE);
    if (!buf)
      hegel_health_fail ("host malloc failed");
    memset (buf, 0xA5, READDIR_BUF_SIZE);
    out = buf;
    outs_len = READDIR_BUF_SIZE;
    fail = false;
  }

  HEGEL_ASSERT_EQ (hunt_nlive, 0, "allocations live before the call");
  hunt_alloc_reset (fail ? 0 : -1);
  r = ntfs_ucstonls (&hunt_vol_utf8, ins, t.n16, &out, outs_len);
  hunt_alloc_reset (-1);

  if (fail) {
    HEGEL_ASSERT_EQ (r, -ENOMEM, "result when the output string cannot be allocated");
    HEGEL_ASSERT_EQ (hunt_nlive, 0, "blocks left after -ENOMEM");
  } else {
    HEGEL_ASSERT_EQ (r, t.n8, "bytes for %d units", t.n16);
    HEGEL_ASSERT (out != NULL, "*outs is NULL after a successful conversion");
    HEGEL_ASSERT_BYTES_EQ (out, t.utf8, (size_t) t.n8, "the UTF-8 name");
    HEGEL_ASSERT_EQ (out[t.n8], 0, "terminator after %d bytes", t.n8);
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

static void test_ill_formed (hegel_testcase *tc)
{
  int            len = hegel_draw_int (tc, 1, 24);
  uint16_t      *u = hegel_alloc (tc, ((size_t) len + 1) * sizeof (uint16_t));
  uint8_t       *want = hegel_alloc (tc, (size_t) len * 3 + 1);
  int            i, n8 = 0;
  __le16        *ins;
  unsigned char *out = NULL;
  int            r;

  for (i = 0; i < len; i++) {
    switch (hegel_draw_int (tc, 0, 9)) {
    case 0:
    case 1:
    case 2:
    case 3:
      u[i] = (uint16_t) hegel_draw_int (tc, 0x01, 0x7f);
      break;
    case 4:
    case 5:
      u[i] = (uint16_t) hegel_draw_int (tc, 0xD800, 0xDBFF);
      break;
    case 6:
    case 7:
      u[i] = (uint16_t) hegel_draw_int (tc, 0xDC00, 0xDFFF);
      break;
    case 8:
      u[i] = (uint16_t) hegel_draw_int (tc, 0, 0xffff);
      break;
    default:
      u[i] = 0;
      break;
    }
  }
  hunt_note_units (tc, "name", u, (uint32_t) len);

  /* The model: stop at U+0000, pair up surrogates, leave lone ones out. */
  for (i = 0; i < len && u[i] != 0;) {
    bool high = u[i] >= 0xD800 && u[i] <= 0xDBFF;
    bool low = u[i] >= 0xDC00 && u[i] <= 0xDFFF;

    if (high && i + 1 < len && u[i + 1] >= 0xDC00 && u[i + 1] <= 0xDFFF) {
      uint32_t cp = 0x10000 + (((uint32_t) u[i] - 0xD800) << 10) + (u[i + 1] - 0xDC00);

      n8 += hunt_utf8_encode (cp, want + n8);
      i += 2;
    } else if (high || low) {
      i += 1;
    } else {
      n8 += hunt_utf8_encode (u[i], want + n8);
      i += 1;
    }
  }

  ins = hunt_exact_copy (u, (size_t) len * sizeof (uint16_t));

  HEGEL_ASSERT_EQ (hunt_nlive, 0, "allocations live before the call");
  hunt_alloc_reset (-1);
  r = ntfs_ucstonls (&hunt_vol_utf8, ins, len, &out, 0);

  HEGEL_ASSERT_EQ (r, n8, "bytes for %d units", len);
  HEGEL_ASSERT (out != NULL, "*outs is NULL after a successful conversion");
  HEGEL_ASSERT_BYTES_EQ (out, want, (size_t) n8, "the UTF-8 name");
  HEGEL_ASSERT_EQ (out[n8], 0, "terminator after %d bytes", n8);
  kfree (out);
  HEGEL_ASSERT_EQ (hunt_nlive, 0, "blocks left after kfree of the name");

  free (ins);
}

int main (void)
{
  /* Two runs in one binary (run 1 and run 2 in a reproduce line). */
  int rc = hegel_run_test_result_n (test_well_formed, 1500);

  rc |= hegel_run_test_result_n (test_ill_formed, 2000);
  return rc;
}
