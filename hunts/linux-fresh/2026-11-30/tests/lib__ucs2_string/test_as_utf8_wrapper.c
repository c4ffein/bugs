/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    include/linux/ucs2_string.h  ucs2_as_utf8() (inline), over
**            lib/ucs2_string.c  ucs2_strnlen() and ucs2_as_utf8_l()
** Property:  converting a name into a fixed destination of `maxlength` bytes,
**            r = ucs2_as_utf8 (dest, src, maxlength):
**              - writes nothing past dest[maxlength - 1], r <= maxlength;
**              - dest[0..r) is the UTF-8 of the first k units of the string,
**                whole characters only, and k is the most that fits (the
**                string being src up to its NUL, or its first maxlength
**                units if no NUL comes before);
**              - when r < maxlength the result is a C string of length r:
**                dest[r] == 0 and no zero byte before it;
**              - reads no unit past src's NUL, nor past src[maxlength - 1].
** Contract:  include/linux/ucs2_string.h:21-27 (limit = ucs2_strnlen (src,
**            maxlength)) and the comment at lib/ucs2_string.c:125-132.
**            Callers with a fixed destination: drivers/net/hyperv/
**            rndis_filter.c:1463 (wname[256] filled by the host, ifalias[256],
**            maxlength 256; then strcmp (ifalias, ...) and
**            dev_set_alias (net, ifalias, len)), drivers/firmware/efi/
**            efi-pstore.c:93 (name[66], maxlength 66, then sscanf (name, ...)),
**            drivers/firmware/efi/efi.c:302 (utf8_name[16], maxlength
**            limit - 1, then strncmp (utf8_name, efivar_ssdt, limit)).
** Inputs:    maxlength = 0..40.  The source is either n = 0..60 non-NUL units
**            and a NUL (buffer of n + 1 units: an EFI variable name), or
**            exactly maxlength non-NUL units and no NUL (the rndis shape: a
**            source array as many units long as the destination has bytes).
**            Anything else would let the wrapper read past the source, which
**            is the caller's side of the contract.
** Would catch: the wrapper bounding the source by the wrong count (a short
**            name cut, or a unit read past the array); a terminator at
**            dest[maxlength]; a cut character at the end of a full buffer;
**            an interior zero byte.
** Artifact risk: none known.  Note what is NOT asserted: a NUL when the
**            output fills the buffer.  The documented behaviour is no NUL
**            then (the buffer here has no room for one, so ASan checks it),
**            and the event "output fills the buffer, no NUL" counts those
**            cases under HEGEL_STATISTICS=1.  The three callers above read
**            dest as a C string afterwards; whether each of them copes with
**            a full buffer is their property, not this file's (see the
**            suspects in the wiki). */
#include "common.h"

#define MAX_DEST  40
#define MAX_CHARS 60

static void test_as_utf8_wrapper (hegel_testcase *tc)
{
  size_t maxlength = hegel_draw_usize (tc, 0, MAX_DEST);
  bool   terminated = hegel_draw_bool (tc);
  size_t n = terminated ? hegel_draw_usize (tc, 0, MAX_CHARS) : maxlength;
  ucs2_char_t *chars = gen_chars (tc, n);               /* n units, then a NUL */
  size_t src_units = terminated ? n + 1 : n;
  size_t take = n < maxlength ? n : maxlength;          /* units the wrapper may convert */

  char note[160];
  snprintf (note, sizeof note, "maxlength=%zu n=%zu terminated=%d src_units=%zu",
            maxlength, n, (int) terminated, src_units);
  hegel_note (tc, note);

  ucs2_char_t *src = guard_dup (chars, src_units * sizeof *src);
  u8 *dest = guard_malloc (maxlength);                  /* 0xa5 bytes */

  unsigned long r = ucs2_as_utf8 (dest, src, maxlength);

  check_utf8_output (tc, dest, r, maxlength, chars, take);

  bool filled = r >= maxlength;

  if (!filled) {
    size_t c_len = strnlen ((const char *) dest, maxlength);
    HEGEL_ASSERT_EQ (c_len, r, "dest read as a C string, maxlength=%zu", maxlength);
  }

  guard_free (dest);
  guard_free (src);

  /* an engine call: after the buffers are gone */
  if (filled)
    hegel_event (tc, "output fills the buffer, no NUL");
}

int main (void)
{
  hegel_run_test_n (test_as_utf8_wrapper, 3000);
  return 0;
}
