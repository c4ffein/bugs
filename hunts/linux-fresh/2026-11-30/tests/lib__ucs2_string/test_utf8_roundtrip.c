/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/ucs2_string.c  ucs2_utf8size(), ucs2_as_utf8_l() through
**            the inline ucs2_as_utf8() of include/linux/ucs2_string.h
** Property:  for a NUL-terminated UCS-2 string s, with size = ucs2_utf8size (s):
**              - size is the UTF-8 length of s (1, 2 or 3 bytes per unit);
**              - ucs2_as_utf8 (dest, s, size) returns size and writes exactly
**                dest[0..size): no terminator, no byte beyond;
**              - decoding those bytes as UTF-8 gives s back, unit for unit.
** Contract:  the two functions are used as a pair, size first, by
**            fs/efivarfs/vars.c:232-240 (efivar_get_utf8name: kmalloc of
**            len + 1 + GUID + 1, then name[len] = '-' right after the
**            conversion) and :262-268 (efivar_validate: kmalloc of
**            utf8_size + 1, the caller stores the NUL itself).  Both need
**            the conversion to fill exactly `size` bytes.  The comment above
**            ucs2_as_utf8_l (lib/ucs2_string.c:125-132): "The return value
**            is the number of bytes copied", "No NUL character will be
**            appended if the output length equals @maxlength".  The names
**            those callers convert come from firmware and from userspace
**            (efivarfs file names).
** Inputs:    0..48 units, none 0, a quarter of them on the 0x7f/0x80 and
**            0x7ff/0x800 boundaries, the surrogate range or 0xffff; source
**            buffer of exactly n + 1 units, destination of exactly size
**            bytes (so a stray terminator at dest[size] is an ASan report).
** Would catch: ucs2_utf8size and the encoder disagreeing at 0x80 or 0x800
**            (a short buffer in efivar_get_utf8name); a wrong mask or shift
**            in a lead or continuation byte; an overlong form; a terminator
**            written when the output fills the buffer; a character dropped
**            because the wrapper bounded the source by too small a count.
** Artifact risk: the decoder accepts U+D800..U+DFFF as three-byte sequences
**            where RFC 3629 does not: UCS-2 has no surrogate pairs, the code
**            encodes each unit alone, and nothing in the kernel says
**            otherwise.  So this test says nothing about surrogates being
**            encoded that way; it would be an artifact to make it. */
#include "common.h"

#define MAX_CHARS 48

static void test_utf8_roundtrip (hegel_testcase *tc)
{
  size_t n = hegel_draw_usize (tc, 0, MAX_CHARS);
  ucs2_char_t *chars = gen_chars (tc, n);               /* n units, then a NUL */
  ucs2_char_t *back = hegel_alloc (tc, (n + 1) * sizeof *back);
  size_t want = 0;

  for (size_t i = 0; i < n; i++)
    want += utf8_len (chars[i]);

  char note[120];
  snprintf (note, sizeof note, "n=%zu utf8 bytes expected=%zu", n, want);
  hegel_note (tc, note);

  ucs2_char_t *src = guard_dup (chars, (n + 1) * sizeof *src);

  unsigned long size = ucs2_utf8size (src);
  HEGEL_ASSERT_EQ (size, want, "ucs2_utf8size of %zu units", n);

  u8 *dest = guard_malloc (size);                       /* not one byte more */
  unsigned long r = ucs2_as_utf8 (dest, src, size);
  HEGEL_ASSERT_EQ (r, size, "ucs2_as_utf8 into a buffer of ucs2_utf8size bytes");

  long k = utf8_decode_all (dest, r, back, n);
  HEGEL_ASSERT_EQ (k, (long) n, "units decoded from the %lu bytes (-1: not UTF-8)", r);
  HEGEL_ASSERT_BYTES_EQ (back, chars, n * sizeof *back, "decoded units differ from the source");

  guard_free (dest);
  guard_free (src);
}

int main (void)
{
  hegel_run_test_n (test_utf8_roundtrip, 3000);
  return 0;
}
