/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/ucs2_string.c  ucs2_strscpy()
** Property:  1 (test_strscpy): with a source of n characters and a
**            destination of count units,
**              - count == 0: returns -E2BIG and touches neither buffer;
**              - the string and its NUL fit (n < count): returns n, and
**                dst[0..n] is src[0..n], terminator included;
**              - otherwise: returns -E2BIG, dst[0..count-2] is
**                src[0..count-2] and dst[count-1] is NUL;
**            and in every case nothing past dst[count-1] is written and
**            nothing past src[count-1] (or past src's NUL) is read.
**            2 (test_strscpy_huge_count): whatever count above SSIZE_MAX is
**            claimed, the call returns -E2BIG or a complete copy, and writes
**            no more than the n + 1 units a complete copy needs.
** Contract:  lib/ucs2_string.c:35-51, the kernel-doc: "Like strscpy(), only
**            for UCS2 strings", "always NUL-terminated, unless it's
**            zero-sized", "Return: The number of characters copied ... or
**            -E2BIG if @count is 0 or @src was truncated".  The source bound
**            is what drivers/firmware/qcom/qcom_qseecom_uefisecapp.c:622
**            relies on: it copies a name out of a response from the secure
**            world, name_size / 2 units long with no promise of a NUL, with
**            count = name_size / 2, and treats a negative return as a device
**            error; :354 and :486 pass count = strnlen + 1.
** Inputs:    n = 0..48 non-NUL units.  Terminated source: n + 1 units, count
**            0..n+3 (too small, exact fit n + 1, roomy).  Unterminated
**            source: exactly n units, count 0..n (the caller above).  Both
**            buffers are exactly as long as stated.
** Would catch: a missing terminator on truncation; the terminator written at
**            dst[count]; a return of count instead of -E2BIG, or n + 1 for n;
**            src[count] read to decide whether the string was cut; a count
**            above SSIZE_MAX compared as a negative number, ending in a
**            store at dst[count - 1].
** Artifact risk: the kernel-doc does not say what a count above SSIZE_MAX
**            returns, so property 2 accepts both outcomes the doc allows
**            (the code returns -E2BIG).  Nothing is asserted about dst units
**            after the terminator: strscpy semantics leave them unspecified. */
#include "common.h"

#define MAX_CHARS 48

static void test_strscpy (hegel_testcase *tc)
{
  bool   terminated = hegel_draw_bool (tc);
  size_t n = hegel_draw_usize (tc, 0, MAX_CHARS);
  ucs2_char_t *chars = gen_chars (tc, n);               /* n units, then a NUL */
  size_t src_units = terminated ? n + 1 : n;
  size_t count_max = terminated ? n + 3 : n;
  size_t count;

  switch (hegel_draw_int (tc, 0, 2)) {
  case 0:
    count = n;                                          /* one unit short of fitting */
    break;
  case 1:
    count = terminated ? n + 1 : n;                     /* exact fit, when there is one */
    break;
  default:
    count = hegel_draw_usize (tc, 0, count_max);
    break;
  }

  char note[160];
  snprintf (note, sizeof note, "n=%zu terminated=%d src_units=%zu count=%zu",
            n, (int) terminated, src_units, count);
  hegel_note (tc, note);

  ucs2_char_t *src = guard_dup (chars, src_units * sizeof *src);
  ucs2_char_t *dst = guard_malloc (count * sizeof *dst);        /* 0xa5a5 units */

  ssize_t r = ucs2_strscpy (dst, src, count);

  if (count == 0) {
    HEGEL_ASSERT_EQ (r, -E2BIG, "count == 0");
  } else if (terminated && n < count) {
    HEGEL_ASSERT_EQ (r, (ssize_t) n, "the string fits: n=%zu count=%zu", n, count);
    HEGEL_ASSERT_BYTES_EQ (dst, chars, (n + 1) * sizeof *dst,
                           "copy with its terminator, n=%zu count=%zu", n, count);
  } else {
    HEGEL_ASSERT_EQ (r, -E2BIG, "truncated: n=%zu count=%zu terminated=%d",
                     n, count, (int) terminated);
    HEGEL_ASSERT_BYTES_EQ (dst, chars, (count - 1) * sizeof *dst,
                           "truncated copy, n=%zu count=%zu", n, count);
    HEGEL_ASSERT_EQ (dst[count - 1], 0, "terminator after truncation, n=%zu count=%zu",
                     n, count);
  }

  guard_free (dst);
  guard_free (src);
}

static void test_strscpy_huge_count (hegel_testcase *tc)
{
  size_t n = hegel_draw_usize (tc, 0, 16);
  ucs2_char_t *chars = gen_chars (tc, n);
  size_t count = hegel_draw_bool (tc)
                   ? (size_t) SSIZE_MAX + 1 + hegel_draw_usize (tc, 0, 2)
                   : hegel_draw_usize (tc, (size_t) SSIZE_MAX + 1, SIZE_MAX);

  char note[120];
  snprintf (note, sizeof note, "n=%zu count=%zu", n, count);
  hegel_note (tc, note);

  ucs2_char_t *src = guard_dup (chars, (n + 1) * sizeof *src);
  ucs2_char_t *dst = guard_malloc ((n + 1) * sizeof *dst);

  ssize_t r = ucs2_strscpy (dst, src, count);

  if (r != -E2BIG) {
    HEGEL_ASSERT_EQ (r, (ssize_t) n, "neither -E2BIG nor the length, count=%zu", count);
    HEGEL_ASSERT_BYTES_EQ (dst, chars, (n + 1) * sizeof *dst, "copy with its terminator");
  }

  guard_free (dst);
  guard_free (src);
}

int main (void)
{
  int failed = 0;

  failed |= hegel_run_test_result_n (test_strscpy, 3000);
  failed |= hegel_run_test_result_n (test_strscpy_huge_count, 300);
  return failed;
}
