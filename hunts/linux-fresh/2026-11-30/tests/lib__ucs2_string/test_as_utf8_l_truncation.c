/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/ucs2_string.c  ucs2_as_utf8_l()
** Property:  for a source of exactly `limit` units and a destination of
**            exactly `maxlength` bytes, r = ucs2_as_utf8_l (dest, src, limit,
**            maxlength) satisfies
**              - r <= maxlength, and nothing is written past the buffer;
**              - dest[0..r) is whole UTF-8 characters, the encoding of
**                src[0..k) for some k <= limit (never half a character);
**              - k is as large as the space allows: k == limit, or src[k]
**                needs more than the maxlength - r bytes left;
**              - dest[r] == 0 whenever r < maxlength;
**              - src[limit] is never read.
** Contract:  lib/ucs2_string.c:125-132: "Copy at most @limit whole utf8
**            characters to @dest from the ucs2 string @src, using no more
**            than @maxlength bytes of buffer space.  The return value is the
**            number of bytes copied, not including the final NUL character.
**            No NUL character will be appended if the output length equals
**            @maxlength."  Caller: drivers/firmware/efi/libstub/
**            efi-stub-helper.c:360 converts the firmware's load options (the
**            kernel command line) with limit = their length without NUL and
**            maxlength = the pool it allocated, min (3 * chars,
**            COMMAND_LINE_SIZE - 1) + 3, then reads the result as a C string
**            when the return value is below COMMAND_LINE_SIZE.
** Inputs:    limit = 0..40 units, none 0 (every caller takes limit from
**            ucs2_strnlen).  maxlength: the exact encoded size, 1..4 above
**            it, 1..3 below it, or anywhere in 0..size+4; so cuts fall
**            before, inside and after two- and three-byte characters.
** Would catch: a three-byte character started with one or two bytes left
**            (overflow, or a cut sequence); the fit test comparing against
**            the wrong width; the terminator stored at dest[maxlength]; a
**            missing terminator after an early stop; a return value counting
**            the terminator; one unit read past limit.
** Artifact risk: none known.  The source holds no NUL because no caller
**            passes one inside limit; what the function does with one (it
**            copies it as a zero byte and goes on) is not checked. */
#include "common.h"

#define MAX_CHARS 40

static void test_as_utf8_l (hegel_testcase *tc)
{
  size_t limit = hegel_draw_usize (tc, 0, MAX_CHARS);
  ucs2_char_t *chars = gen_chars (tc, limit);
  size_t full = 0;                                      /* bytes the whole source needs */
  size_t maxlength;

  for (size_t i = 0; i < limit; i++)
    full += utf8_len (chars[i]);

  switch (hegel_draw_int (tc, 0, 3)) {
  case 0:
    maxlength = full;                                   /* fits with no room for a NUL */
    break;
  case 1:
    maxlength = full + hegel_draw_usize (tc, 1, 4);     /* fits, NUL expected */
    break;
  case 2:                                               /* a few bytes short */
    maxlength = full - hegel_draw_usize (tc, 0, full < 3 ? full : 3);
    break;
  default:
    maxlength = hegel_draw_usize (tc, 0, full + 4);
    break;
  }

  char note[160];
  snprintf (note, sizeof note, "limit=%zu full_utf8_size=%zu maxlength=%zu",
            limit, full, maxlength);
  hegel_note (tc, note);

  ucs2_char_t *src = guard_dup (chars, limit * sizeof *src);    /* no unit after limit */
  u8 *dest = guard_malloc (maxlength);                          /* 0xa5 bytes */

  unsigned long r = ucs2_as_utf8_l (dest, src, limit, maxlength);

  check_utf8_output (tc, dest, r, maxlength, chars, limit);
  if (maxlength >= full)
    HEGEL_ASSERT_EQ (r, full, "the whole source fits in %zu bytes", maxlength);

  guard_free (dest);
  guard_free (src);
}

int main (void)
{
  hegel_run_test_n (test_as_utf8_l, 3000);
  return 0;
}
