/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ntfs/unistr.c  ntfs_nlstoucs(), nls=utf8 path
**            (with fs/nls/nls_base.c utf8s_to_utf16s() / utf8_to_utf32())
** Property:  for ANY bytes without a NUL, judged by a strict UTF-8 decoder
**            written from the encoding's definition: a well-formed name of
**            n units gives n and its UTF-16LE encoding when n <= the limit,
**            -ENAMETOOLONG otherwise; a name whose first ill-formed
**            sequence comes after k units gives -EILSEQ when k <= the limit
**            (when k is beyond it the name is both too long and ill-formed
**            and either error is accepted).  Never a write outside the
**            buffer, never a block left allocated on error.
** Contract:  fs/ntfs/unistr.c:215-237 and 294-302 (-EILSEQ for "characters
**            that cannot be converted to Unicode", -ENAMETOOLONG for a name
**            over the limit).  The bytes are untrusted: a dentry name from
**            userspace (fs/ntfs/namei.c:207), or the buffer of the
**            create-stream ioctl (fs/ntfs/named_stream.c:1422-1427, which
**            rejects only an embedded NUL before converting).
** Inputs:    either 0..48 arbitrary bytes, or a well-formed name with up to
**            three bytes overwritten and up to three cut off the end (so:
**            truncated sequences, stray continuation bytes, overlong forms,
**            encoded surrogates, values above U+10FFFF); a NUL byte is
**            replaced by 0xFF (no caller passes one, and utf8s_to_utf16s
**            would end the name there); heap block of exactly ins_len bytes;
**            limit 255, 256, 4096 or 0..24.
** Would catch: an ill-formed sequence accepted and stored (overlong '/',
**            a surrogate, a 5-byte form); a read past ins_len while
**            decoding a truncated sequence at the end (ASan); the wrong
**            errno; a leak on the -EILSEQ path; a buffer overrun for names
**            at the limit (ASan).
** Artifact risk: the model is a second UTF-8 decoder; if it is wrong the
**            test is.  It rejects exactly what RFC 3629 rejects, and
**            nls_base.c's table (lval / UNICODE_MAX / SURROGATE checks) was
**            read to reject the same set.  ntfs_name_cache object size as
**            in test_nlstoucs_utf8.c. */
#include "common.h"

static void test_nlstoucs_utf8_bytes (hegel_testcase *tc)
{
  int       max_name_len = hunt_draw_max_name_len (tc);
  uint8_t  *in;
  int       len, i, pos, n = 0;
  bool      bad = false;
  uint16_t *units;
  char     *ins;
  __le16   *out = NULL;
  int       r;
  char      note[192];
  int       off;

  if (hegel_draw_bool (tc)) {
    in = hegel_alloc (tc, 64);
    len = hegel_draw_bytes (tc, 0, 48, in, 64);
  } else {
    struct hunt_text t = hunt_draw_text_units (tc, hegel_draw_int (tc, 0, 12));
    int              nmut, cut;

    in = hegel_alloc (tc, (size_t) t.n8 + 1);
    len = t.n8;
    if (len)
      memcpy (in, t.utf8, (size_t) len);
    nmut = hegel_draw_int (tc, 0, 3);
    for (i = 0; i < nmut && len > 0; i++) {
      int at = hegel_draw_int (tc, 0, len - 1);

      in[at] = (uint8_t) hegel_draw_int (tc, 0x01, 0xff);
    }
    cut = hegel_draw_int (tc, 0, len < 3 ? len : 3);
    len -= cut;
  }
  for (i = 0; i < len; i++)
    if (in[i] == 0)
      in[i] = 0xff;

  /* The model: the units of the longest well-formed prefix, and whether
  ** the whole input is well-formed. */
  units = hegel_alloc (tc, ((size_t) len + 2) * sizeof (uint16_t));
  for (pos = 0; pos < len;) {
    uint32_t cp;
    int      used = hunt_utf8_decode (in + pos, len - pos, &cp);

    if (used < 0) {
      bad = true;
      break;
    }
    n += hunt_utf16_encode (cp, units + n);
    pos += used;
  }

  off = snprintf (note, sizeof note, "max_name_len=%d well_formed=%d units=%d bytes(%d):",
                  max_name_len, (int) !bad, n, len);
  for (i = 0; i < len && i < 24; i++)
    off += snprintf (note + off, sizeof note - (size_t) off, " %02x", (unsigned) in[i]);
  hegel_note (tc, note);

  ins = hunt_exact_copy (in, (size_t) len);

  HEGEL_ASSERT_EQ (hunt_nlive, 0, "allocations live before the call");
  hunt_alloc_reset (-1);
  r = ntfs_nlstoucs (&hunt_vol_utf8, ins, len, &out, max_name_len);

  if (!bad && n <= max_name_len) {
    HEGEL_ASSERT_EQ (r, n, "units for a well-formed name that fits");
    HEGEL_ASSERT (out != NULL, "*outs not set on success");
    HEGEL_ASSERT_BYTES_EQ (out, units, (size_t) n * sizeof (uint16_t), "the UTF-16LE name");
    HEGEL_ASSERT_EQ (out[n], 0, "terminator after %d units", n);
    hunt_free_uname (out, max_name_len);
  } else if (!bad) {
    HEGEL_ASSERT_EQ (r, -ENAMETOOLONG, "%d units against a limit of %d", n, max_name_len);
  } else if (n <= max_name_len) {
    HEGEL_ASSERT_EQ (r, -EILSEQ, "ill-formed UTF-8 after %d units (limit %d)",
                     n, max_name_len);
  } else {
    HEGEL_ASSERT (r == -EILSEQ || r == -ENAMETOOLONG,
                  "ill-formed and over-long name: got %d, want -EILSEQ or -ENAMETOOLONG", r);
  }
  HEGEL_ASSERT_EQ (hunt_nlive, 0, "blocks left allocated at the end");

  free (ins);
}

int main (void)
{
  hegel_run_test_n (test_nlstoucs_utf8_bytes, 3000);
  return 0;
}
