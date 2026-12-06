/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/ucs2_string.c  ucs2_strnlen(), ucs2_strlen()
** Property:  ucs2_strnlen (s, maxlength) == min (index of the first NUL,
**            maxlength), and it reads neither past that NUL nor past
**            s[maxlength - 1]; ucs2_strlen (s) is the index of the first NUL.
** Contract:  lib/ucs2_string.c:5 ("Return the number of unicode characters in
**            data"), bounded like strnlen.  Callers size buffers from the
**            result and hand in buffers with no terminator:
**            drivers/firmware/efi/libstub/efi-stub-helper.c:349 (load options,
**            options_size / 2 units, firmware-supplied, may lack a NUL),
**            drivers/firmware/efi/efi-pstore.c:149 (kmemdup of
**            (strnlen + 1) units), drivers/firmware/coreboot/gsmi.c:392
**            (== max means "too long").
** Inputs:    n = 0..64 non-NUL units.  Either a NUL follows (then up to 4
**            more units of anything after it, and maxlength is anything up to
**            SIZE_MAX: ucs2_strlen itself passes ~0UL), or the buffer ends
**            after the n units and maxlength is 0..n, the most a caller may
**            pass for a buffer of n units.  The buffer is exactly that long.
** Would catch: testing the unit before the bound (one unit read past an
**            unterminated buffer); <= for <; a bound taken in bytes; counting
**            past the first NUL; a maxlength of 2^32 or more truncated.
** Artifact risk: none known.  The expected value is where the generator put
**            the NUL, not a second scan. */
#include "common.h"

#define MAX_CHARS 64

static void test_strnlen (hegel_testcase *tc)
{
  static const size_t huge[] = {
    (size_t) INT32_MAX, (size_t) INT32_MAX + 1, (size_t) UINT32_MAX, (size_t) UINT32_MAX + 1,
    (size_t) SSIZE_MAX, (size_t) SSIZE_MAX + 1, SIZE_MAX - 1, SIZE_MAX
  };
  const int n_huge = (int) (sizeof huge / sizeof huge[0]);

  bool   terminated = hegel_draw_bool (tc);
  size_t n = hegel_draw_usize (tc, 0, MAX_CHARS);
  size_t tail = terminated ? hegel_draw_usize (tc, 0, 4) : 0;
  size_t total = terminated ? n + 1 + tail : n;         /* units in the buffer */
  ucs2_char_t *scratch = hegel_alloc (tc, (total + 1) * sizeof *scratch);
  size_t maxlength;

  for (size_t i = 0; i < n; i++)
    scratch[i] = gen_char (tc);
  if (terminated) {
    scratch[n] = 0;
    for (size_t i = 0; i < tail; i++)                   /* after the NUL: anything */
      scratch[n + 1 + i] = (ucs2_char_t) hegel_draw_int (tc, 0, 0xffff);
  }

  if (!terminated) {
    maxlength = hegel_draw_bool (tc) ? n : hegel_draw_usize (tc, 0, n);
  } else {
    switch (hegel_draw_int (tc, 0, 2)) {
    case 0:
      maxlength = hegel_draw_usize (tc, 0, total + 2);  /* around the string */
      break;
    case 1:
      maxlength = huge[hegel_draw_int (tc, 0, n_huge - 1)];
      break;
    default:
      maxlength = hegel_draw_usize (tc, 0, SIZE_MAX);
      break;
    }
  }

  char note[160];
  snprintf (note, sizeof note, "n=%zu terminated=%d units_in_buffer=%zu maxlength=%zu",
            n, (int) terminated, total, maxlength);
  hegel_note (tc, note);

  size_t expect = n < maxlength ? n : maxlength;
  ucs2_char_t *s = guard_dup (scratch, total * sizeof *s);

  unsigned long got = ucs2_strnlen (s, maxlength);
  HEGEL_ASSERT_EQ (got, expect, "ucs2_strnlen, n=%zu maxlength=%zu terminated=%d",
                   n, maxlength, (int) terminated);

  if (terminated) {
    unsigned long len = ucs2_strlen (s);
    HEGEL_ASSERT_EQ (len, n, "ucs2_strlen");
  }

  guard_free (s);
}

int main (void)
{
  hegel_run_test_n (test_strnlen, 2000);
  return 0;
}
