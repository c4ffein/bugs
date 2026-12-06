/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    include/linux/ucs2_string.h  ucs2_as_utf8() (inline) over
**            lib/ucs2_string.c  ucs2_strnlen(), ucs2_as_utf8_l(), called the
**            way two fixed-buffer callers call it.  This file is a WITNESS of
**            two caller-side suspects (see the wiki) and is expected RED: a
**            red here is not a defect of lib/ucs2_string.c, which does what
**            the comment at lib/ucs2_string.c:125-132 says ("No NUL character
**            will be appended if the output length equals @maxlength").
** Property:  1 (test_pstore_shape), drivers/firmware/efi/efi-pstore.c:87-95:
**            a 66-byte array is filled by ucs2_as_utf8 (name, varname, 66)
**            and then parsed by sscanf (name, "dump-type%u-...").  The
**            kernel's number conversion reads digits until it meets a byte
**            that is not one (lib/vsprintf.c:3683, lib/kstrtox.c:67-77: no
**            length bound).  So: after the conversion, the scan "nine
**            literal bytes, then digits" must end on a byte inside the
**            array.
**            2 (test_ssdt_shape), drivers/firmware/efi/efi.c:282-303: a
**            16-byte array is filled by ucs2_as_utf8 (utf8_name, name,
**            limit - 1), limit = min (16, name_size), then compared with
**            strncmp (utf8_name, efivar_ssdt, limit).  So: the byte that
**            decides that strncmp (the first difference, or a NUL) must be
**            one the conversion stored.
** Contract:  what the next call of each caller needs: sscanf takes a
**            NUL-terminated string; strncmp may read up to `limit` bytes of
**            an array of which only the stored bytes are initialised (it is
**            declared inside the loop, efi.c:282, and never cleared).
** Inputs:    1: the name of an EFI variable under the crash-dump GUID, as
**            GetNextVariableName returns it into a 512-byte buffer
**            (efi-pstore.c:174-200, any length up to 255 units; root can
**            create such a variable through efivarfs): "dump-type", then
**            0..120 decimal digits (half the time 55..59 of them, around the
**            57 that fill the array), then 0..8 units of anything, then NUL.
**            2: efivar_ssdt= of 1..15 printable ASCII bytes (the setup
**            function at efi.c:258 accepts strlen < 16), half the time
**            exactly 15; a variable name equal to it, extending it, a prefix
**            of it, or unrelated; name_size either the name's size with its
**            NUL or the 256 the loop starts with.
** Would catch: (as a witness) 1: a variable named "dump-type" plus 57 or
**            more digits leaves name[66] full, without NUL, and the %u
**            conversion reads name[66]; 2: with a 15-byte efivar_ssdt= and a
**            variable name starting with the same 15 characters,
**            utf8_name[0..14] match, no NUL is stored, and strncmp's verdict
**            comes from utf8_name[15], which nothing wrote.  Green would
**            mean ucs2_as_utf8 terminates a full buffer after all, or the
**            suspects are misread.
** Artifact risk: the call lines are retyped here, not compiled from the
**            drivers (each needs its driver's objects), so this shows only
**            that the library, called with those arguments, leaves the
**            buffer in the state the suspect describes.  The scans below are
**            what sscanf and strncmp read by their definitions, not the
**            kernel's own code.  Property 2 treats bytes never stored as
**            "must not decide the result"; whether the kernel build
**            zero-initialises that stack array (CONFIG_INIT_STACK_ALL_ZERO)
**            changes the symptom, not the read. */
#include "common.h"

#define PSTORE_NAME_BYTES 66    /* the caller's array, efi-pstore.c:11,87 */
#define MAX_DIGITS        120
#define MAX_TAIL          8

#define SSDT_NAME_BYTES   16    /* the caller's arrays, efi.c:249-250,282 */
#define SSDT_FIRST_SIZE   256   /* efi.c:268 */
#define MAX_EXTRA         8
#define MAX_NAME          24    /* >= SSDT_NAME_BYTES - 1 + MAX_EXTRA */

static void test_pstore_shape (hegel_testcase *tc)
{
  static const char prefix[] = "dump-type";
  const size_t n_prefix = sizeof prefix - 1;
  const size_t fill = PSTORE_NAME_BYTES - n_prefix;     /* digits that fill the array */
  size_t n_digits = hegel_draw_bool (tc) ? hegel_draw_usize (tc, fill - 2, fill + 2)
                                         : hegel_draw_usize (tc, 0, MAX_DIGITS);
  size_t n_tail = hegel_draw_usize (tc, 0, MAX_TAIL);
  size_t n = n_prefix + n_digits + n_tail;
  ucs2_char_t *chars = hegel_alloc (tc, (n + 1) * sizeof *chars);

  for (size_t i = 0; i < n_prefix; i++)
    chars[i] = (ucs2_char_t) (unsigned char) prefix[i];
  for (size_t i = 0; i < n_digits; i++)
    chars[n_prefix + i] = (ucs2_char_t) hegel_draw_int (tc, '0', '9');
  for (size_t i = 0; i < n_tail; i++)
    chars[n_prefix + n_digits + i] = gen_char (tc);
  /* chars[n] is the NUL: hegel_alloc zeroes */

  char note[160];
  snprintf (note, sizeof note, "variable name: \"dump-type\" + %zu digits + %zu other units",
            n_digits, n_tail);
  hegel_note (tc, note);

  ucs2_char_t *varname = guard_dup (chars, (n + 1) * sizeof *varname);
  u8 *name = guard_malloc (PSTORE_NAME_BYTES);

  unsigned long r = ucs2_as_utf8 (name, varname, PSTORE_NAME_BYTES);

  HEGEL_ASSERT_LE (r, PSTORE_NAME_BYTES, "more bytes reported than name[] holds");
  if (r < PSTORE_NAME_BYTES)
    HEGEL_ASSERT_EQ (name[r], 0, "no NUL at name[%lu] although there is room", r);

  /* What the parse reads of name[0..r): the literal, then digits. */
  size_t i = 0;

  while (i < r && i < n_prefix && name[i] == (u8) prefix[i])
    i++;
  if (i == n_prefix) {
    while (i < r && name[i] >= '0' && name[i] <= '9')
      i++;
  }

  /* i < r: the scan stopped on a converted byte.  i == r < 66: it stops on
  ** the NUL at name[r].  i == r == 66: the next byte it reads is name[66]. */
  HEGEL_ASSERT (i < r || r < PSTORE_NAME_BYTES,
                "name[%d] holds \"dump-type\" and %lu digits, no NUL: the number "
                "conversion of sscanf (name, \"dump-type%%u-...\") reads name[%d], past the array",
                PSTORE_NAME_BYTES, r - (unsigned long) n_prefix, PSTORE_NAME_BYTES);

  guard_free (name);
  guard_free (varname);
}

static void test_ssdt_shape (hegel_testcase *tc)
{
  size_t n_ssdt = hegel_draw_bool (tc) ? SSDT_NAME_BYTES - 1
                                       : hegel_draw_usize (tc, 1, SSDT_NAME_BYTES - 1);
  u8 ssdt[SSDT_NAME_BYTES] = { 0 };                     /* zero-padded, as the static array */
  ucs2_char_t *chars = hegel_alloc (tc, (MAX_NAME + 1) * sizeof *chars);
  size_t m;                                             /* units in the variable's name */

  for (size_t i = 0; i < n_ssdt; i++)
    ssdt[i] = (u8) hegel_draw_int (tc, 0x21, 0x7e);

  switch (hegel_draw_int (tc, 0, 3)) {
  case 0:                                               /* the variable asked for */
    m = n_ssdt;
    for (size_t i = 0; i < m; i++)
      chars[i] = ssdt[i];
    break;
  case 1:                                               /* a longer name, same start */
    m = n_ssdt + hegel_draw_usize (tc, 1, MAX_EXTRA);
    for (size_t i = 0; i < n_ssdt; i++)
      chars[i] = ssdt[i];
    for (size_t i = n_ssdt; i < m; i++)
      chars[i] = gen_char (tc);
    break;
  case 2:                                               /* a prefix of it */
    m = hegel_draw_usize (tc, 0, n_ssdt);
    for (size_t i = 0; i < m; i++)
      chars[i] = ssdt[i];
    break;
  default:                                              /* unrelated */
    m = hegel_draw_usize (tc, 0, MAX_NAME);
    for (size_t i = 0; i < m; i++)
      chars[i] = gen_char (tc);
    break;
  }
  /* chars[m] is the NUL: hegel_alloc zeroes */

  /* What GetNextVariableName left in name_size: the size of this name with
  ** its NUL, or (firmware that does not update it) the buffer's size. */
  unsigned long name_size = hegel_draw_bool (tc) ? (m + 1) * sizeof (ucs2_char_t)
                                                 : SSDT_FIRST_SIZE;
  unsigned long limit = name_size < SSDT_NAME_BYTES ? name_size : SSDT_NAME_BYTES;

  char note[160];
  snprintf (note, sizeof note, "efivar_ssdt of %zu bytes, variable name of %zu units, limit=%lu",
            n_ssdt, m, limit);
  hegel_note (tc, note);

  ucs2_char_t *name = guard_dup (chars, (m + 1) * sizeof *name);
  u8 *utf8_name = guard_malloc (SSDT_NAME_BYTES);

  unsigned long r = ucs2_as_utf8 (utf8_name, name, limit - 1);

  HEGEL_ASSERT_LE (r, limit - 1, "more bytes reported than asked for");

  /* Bytes of utf8_name the conversion stored: r, and the NUL when there was
  ** room for it (checked by test_as_utf8_wrapper.c). */
  size_t stored = r < limit - 1 ? r + 1 : r;

  /* strncmp (utf8_name, efivar_ssdt, limit) reads index 0, 1, ... and is
  ** decided at the first index where the two bytes differ or are NUL.
  ** stored <= limit - 1 <= 15, so ssdt[i] is inside its array. */
  size_t i = 0;

  while (i < stored && utf8_name[i] == ssdt[i] && utf8_name[i] != 0)
    i++;

  HEGEL_ASSERT (i < stored,
                "strncmp (utf8_name, efivar_ssdt, %lu) is decided by utf8_name[%zu], but the "
                "conversion stored only utf8_name[0..%zu): all of them match, none is NUL",
                limit, stored, stored);

  guard_free (utf8_name);
  guard_free (name);
}

int main (void)
{
  int failed = 0;

  failed |= hegel_run_test_result_n (test_pstore_shape, 1000);
  failed |= hegel_run_test_result_n (test_ssdt_shape, 2000);
  return failed;
}
