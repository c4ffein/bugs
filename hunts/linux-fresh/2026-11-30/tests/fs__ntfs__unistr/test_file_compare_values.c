/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ntfs/unistr.c  ntfs_file_compare_values()
** Property:  two $FILE_NAME keys compare as their names collate
**            (file_name[0 .. file_name_length)), and the invalid-character
**            check is dropped exactly when the FIRST key is in the POSIX
**            namespace, whatever the namespace of the second.
** Contract:  fs/ntfs/unistr.c:201-206 (the comment on POSIX names);
**            fs/ntfs/collate.c:96-108 (ntfs_collate_file_name: the
**            COLLATION_FILE_NAME rule of the directory index, called with
**            check_invalid = true, IGNORE_CASE then CASE_SENSITIVE).
** Inputs:    two keys in heap blocks of exactly 66 + 2 * file_name_length
**            bytes (the fixed part filled with 0xEE: only the two length /
**            type bytes and the name mean anything here); names of 0..8
**            units as in test_collate_model; namespaces 0..3 or any byte.
** Would catch: the second key's namespace consulted instead of the first;
**            a length taken from the wrong key; a read past a key's name
**            (ASan); the POSIX exemption applied to non-POSIX names.
** Artifact risk: struct file_name_attr is reproduced in shim/ntfs_shim.h
**            (fs/ntfs/layout.h:1102); both the test and the kernel code use
**            that one definition, so a slip in it would not change a
**            verdict.  Upcase tables as in test_collate_model. */
#include "common.h"

static struct file_name_attr *make_key (const uint16_t *name, uint32_t len, uint8_t type)
{
  size_t                 size = sizeof (struct file_name_attr) + len * sizeof (__le16);
  struct file_name_attr *fn = malloc (size);

  if (!fn) {
    hegel_health_fail ("host malloc failed");
    return NULL;
  }
  memset (fn, 0xEE, size);
  fn->file_name_length = (u8) len;
  fn->file_name_type = type;
  if (len)
    memcpy ((uint8_t *) fn + sizeof (struct file_name_attr), name, len * sizeof (__le16));
  return fn;
}

static uint8_t draw_namespace (hegel_testcase *tc)
{
  if (hegel_draw_int (tc, 0, 7) == 7)
    return (uint8_t) hegel_draw_int (tc, 0, 255);
  return (uint8_t) hegel_draw_int (tc, FILE_NAME_POSIX, FILE_NAME_WIN32_AND_DOS);
}

static void test_file_compare_values (hegel_testcase *tc)
{
  uint32_t               uplen = hunt_draw_uplen (tc);
  uint16_t              *up = hunt_draw_upcase (tc, uplen);
  struct hunt_pair       p = hunt_draw_name_pair (tc, up, uplen, 0, 8);
  uint8_t                type1 = draw_namespace (tc);
  uint8_t                type2 = draw_namespace (tc);
  bool                   ic = hegel_draw_bool (tc);
  bool                   check_invalid = hegel_draw_bool (tc);
  struct file_name_attr *k1, *k2;
  __le16                *kup;
  int                    got, want;
  char                   note[128];

  hunt_note_units (tc, "name1", p.a, p.la);
  hunt_note_units (tc, "name2", p.b, p.lb);
  snprintf (note, sizeof note, "type1=%u type2=%u ic=%d check_invalid=%d upcase_len=%u",
            (unsigned) type1, (unsigned) type2, (int) ic, (int) check_invalid,
            (unsigned) uplen);
  hegel_note (tc, note);

  k1 = make_key (p.a, p.la, type1);
  k2 = make_key (p.b, p.lb, type2);
  kup = hunt_exact_copy (up, uplen * sizeof (uint16_t));

  got = ntfs_file_compare_values (k1, k2, check_invalid,
                                  ic ? IGNORE_CASE : CASE_SENSITIVE, kup, uplen);
  want = hunt_model_collate (p.a, p.la, p.b, p.lb,
                             check_invalid && type1 != FILE_NAME_POSIX, ic, up, uplen);
  HEGEL_ASSERT_EQ (got, want, "ntfs_file_compare_values against the name collation");

  free (k1);
  free (k2);
  free (kup);
}

int main (void)
{
  hegel_run_test_n (test_file_compare_values, 2000);
  return 0;
}
