/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/ucs2_string.c  ucs2_strsize()
** Property:  for a buffer of `bytes` bytes, ucs2_strsize (data, maxlength) is
**            2 * min (index of the first NUL unit, maxlength / 2): the size in
**            bytes of the string without its terminator, never more than
**            maxlength, and no byte past data[maxlength - 1] is read, also
**            when maxlength is odd.
** Contract:  lib/ucs2_string.c:24 ("Return the number of bytes is the length
**            of this string").  fs/efivarfs/vars.c:102 passes what is left of
**            a variable's data (len - 6 bytes, any parity, written by
**            userspace through efivarfs) and adds 2 for the terminator;
**            drivers/firmware/efi/vars.c:218 and
**            arch/x86/platform/efi/efi_64.c:593 pass a NUL-terminated name
**            with the fixed bound EFI_VAR_NAME_LEN.
** Inputs:    a buffer of exactly bytes = 0..97 bytes holding bytes / 2 whole
**            units (and one stray byte of any value when bytes is odd); a NUL
**            unit at a drawn index or none; units after the NUL are anything.
**            maxlength == bytes, or less; above bytes only when there is a
**            NUL (the fixed-bound callers).
** Would catch: rounding maxlength / 2 up (reads one unit past an odd-sized
**            buffer); treating maxlength as a unit count (reads twice too
**            far); returning units for bytes; a lone zero byte taken for the
**            terminator.
** Artifact risk: none known.  The expected value is where the generator put
**            the NUL. */
#include "common.h"

#define MAX_BYTES 97

static void test_strsize (hegel_testcase *tc)
{
  size_t bytes = hegel_draw_usize (tc, 0, MAX_BYTES);
  size_t whole = bytes / 2;                             /* whole units in the buffer */
  bool   has_nul = whole > 0 && hegel_draw_bool (tc);
  size_t nul_at = has_nul ? hegel_draw_usize (tc, 0, whole - 1) : whole;
  ucs2_char_t *units = hegel_alloc (tc, (whole + 1) * sizeof *units);
  unsigned char stray = 0;
  unsigned long maxlength;

  for (size_t i = 0; i < whole; i++) {
    if (i < nul_at)
      units[i] = gen_char (tc);
    else if (i == nul_at)
      units[i] = 0;
    else
      units[i] = (ucs2_char_t) hegel_draw_int (tc, 0, 0xffff);
  }
  if (bytes % 2 == 1)
    stray = (unsigned char) hegel_draw_int (tc, 0, 255);

  switch (hegel_draw_int (tc, 0, has_nul ? 2 : 1)) {
  case 0:
    maxlength = bytes;                                  /* the whole buffer */
    break;
  case 1:
    maxlength = hegel_draw_usize (tc, 0, bytes);
    break;
  default:                                              /* NUL-terminated, loose bound */
    maxlength = hegel_draw_bool (tc) ? 1024 : hegel_draw_usize (tc, bytes, SIZE_MAX);
    break;
  }

  char note[160];
  snprintf (note, sizeof note, "bytes=%zu nul_at=%zu (none when == %zu) maxlength=%lu",
            bytes, nul_at, whole, maxlength);
  hegel_note (tc, note);

  /* nul_at == whole when there is no NUL: the string runs to the buffer's end */
  unsigned long bound_units = maxlength / 2;
  unsigned long expect = 2 * (nul_at < bound_units ? nul_at : bound_units);

  unsigned char *raw = guard_malloc (bytes);            /* 16-byte aligned start */
  if (whole > 0)
    memcpy (raw, units, whole * sizeof *units);
  if (bytes % 2 == 1)
    raw[bytes - 1] = stray;

  unsigned long got = ucs2_strsize ((const ucs2_char_t *) raw, maxlength);
  HEGEL_ASSERT_EQ (got, expect, "bytes=%zu nul_at=%zu maxlength=%lu", bytes, nul_at, maxlength);

  guard_free (raw);
}

int main (void)
{
  hegel_run_test_n (test_strsize, 2000);
  return 0;
}
