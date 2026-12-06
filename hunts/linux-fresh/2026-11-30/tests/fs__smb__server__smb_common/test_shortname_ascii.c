/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/smb/server/smb_common.c  ksmbd_extract_shortname()
** Property:  for an ASCII file name that does not start with a dot, the
**            short name handed to the UTF-16 converter is a NUL-terminated
**            8.3 name: at most 12 characters, no lowercase letter, a stem of
**            at most 8 characters made of the first (up to five) non-dot
**            characters of the long name in upper case, '~' and two
**            characters of the mangling alphabet, then - exactly when the
**            long name has a dot - '.' and the first (up to three) characters
**            of what follows the last dot, in upper case.  The return value
**            is the byte length of that name in UTF-16, the conversion
**            happens once, unmapped, with the connection's charset, into the
**            caller's buffer, and the result is the same on a second call.
** Contract:  kernel-doc smb_common.c:521-528 ("get shortname from long
**            filename ... Return: shortname length"); MS-FSCC 2.1.5.2.1 (an
**            8.3 name is at most 8 + 1 + 3 characters) and the 24-byte
**            ShortName fields of MS-FSCC 2.4 it fills; caller smb2pdu.c:7311
**            copies the return value into FileNameLength.
** Inputs:    names of 1..255 bytes (NAME_MAX; the caller passes a dentry
**            name), printable ASCII without '/', dots and '~' made frequent,
**            first character never '.'; the long name is an exact-size heap
**            string and the output buffer exactly 13 UTF-16 units (12
**            characters and the terminator smb_strtoUTF16 writes).
** Would catch: a base or extension copy that overflows out[13] or drops its
**            NUL (ASan, in the kernel function or in the 26-byte buffer); a
**            length that disagrees with the string; an extension taken from
**            the first dot instead of the last; lowercase left in the name.
** Artifact risk: smbConvertToUTF16 is the stub of common.h, which writes
**            one unit per byte as the real converter does for ASCII, so this
**            test is restricted to ASCII names (see test_shortname_utf8.c).
**            toupper is the kernel's (lib/ctype.c is compiled in). */

#include "common.h"

static const char mangle_alphabet[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ_-!@#$%";

static char
ascii_upper (char c)
{
  return (c >= 'a' && c <= 'z') ? (char) (c - 'a' + 'A') : c;
}

static char
draw_name_char (hegel_testcase * tc, bool allow_dot)
{
  int kind = hegel_draw_int (tc, 0, 5);
  char c;

  if (kind == 0 && allow_dot)
    return '.';
  if (kind == 1)
    return '~';
  c = (char) hegel_draw_int (tc, 0x20, 0x7e);
  if (c == '/' || (c == '.' && !allow_dot))
    c = '_';
  return c;
}

static void
test_shortname_ascii (hegel_testcase * tc)
{
  struct ksmbd_conn conn;
  char * name, * shortname, * shortname2;
  const char * src, * long_dot, * src_dot;
  char src_copy[sizeof (shim.conv_src)];
  size_t len, i, src_len, stem_len, nondot, base_len;
  int ret, ret2;
  char note[300];

  shim_reset ();
  len = hegel_draw_bool (tc) ? (size_t) hegel_draw_int (tc, 1, 16)
                             : (size_t) hegel_draw_int (tc, 1, 255);
  name = malloc (len + 1);
  shortname = malloc (26);
  shortname2 = malloc (26);
  if (!name || !shortname || !shortname2)
    hegel_health_fail ("out of memory");
  for (i = 0; i < len; i++)
    name[i] = draw_name_char (tc, i > 0);
  name[len] = '\0';
  memset (shortname, 0xaa, 26);
  memset (shortname2, 0x55, 26);

  snprintf (note, sizeof (note), "long name (%zu bytes): \"%s\"", len, name);
  hegel_note (tc, note);

  memset (&conn, 0, sizeof (conn));
  conn.local_nls = SHIM_NLS;

  ret = ksmbd_extract_shortname (&conn, name, shortname);

  HEGEL_ASSERT_EQ (shim.conv_calls, 1, "one conversion per short name");
  HEGEL_ASSERT (shim.conv_target == (const __le16 *) shortname, "converted into another buffer");
  HEGEL_ASSERT (shim.conv_cp == SHIM_NLS, "converted with another charset");
  HEGEL_ASSERT_EQ (shim.conv_mapchars, 0);
  HEGEL_ASSERT (!shim.conv_src_unterminated, "the short name is not NUL-terminated");

  src = shim.conv_src;
  src_len = shim.conv_src_len;
  HEGEL_ASSERT_LE (src_len, 12, "an 8.3 name has at most 12 characters, got \"%s\"", src);
  HEGEL_ASSERT_EQ (ret, 2 * src_len, "returned length vs UTF-16 bytes of \"%s\"", src);
  for (i = 0; i < src_len; i++)
    HEGEL_ASSERT (!(src[i] >= 'a' && src[i] <= 'z'), "lowercase in short name \"%s\"", src);

  long_dot = strrchr (name, '.');
  src_dot = strrchr (src, '.');
  if (long_dot)
    {
      size_t ext_len = strlen (long_dot + 1);

      if (ext_len > 3)
        ext_len = 3;
      HEGEL_ASSERT (src_dot != NULL, "the long name has an extension, \"%s\" has none", src);
      HEGEL_ASSERT_EQ (strlen (src_dot + 1), ext_len, "extension of \"%s\"", src);
      for (i = 0; i < ext_len; i++)
        HEGEL_ASSERT_EQ (src_dot[1 + i], ascii_upper (long_dot[1 + i]),
                         "extension character %zu of \"%s\"", i, src);
      stem_len = (size_t) (src_dot - src);
    }
  else
    {
      HEGEL_ASSERT (src_dot == NULL, "the long name has no dot, \"%s\" has one", src);
      stem_len = src_len;
    }

  HEGEL_ASSERT_GE (stem_len, 3, "stem of \"%s\" has no room for the ~XX suffix", src);
  HEGEL_ASSERT_LE (stem_len, 8, "stem of \"%s\" is longer than 8 characters", src);
  HEGEL_ASSERT_EQ (src[stem_len - 3], '~', "mangle marker of \"%s\"", src);
  HEGEL_ASSERT (strchr (mangle_alphabet, src[stem_len - 2]) != NULL
                && strchr (mangle_alphabet, src[stem_len - 1]) != NULL,
                "mangle characters of \"%s\" are outside the alphabet", src);

  nondot = 0;
  base_len = stem_len - 3;
  for (i = 0; i < len && nondot < 5; i++)
    if (name[i] != '.')
      {
        HEGEL_ASSERT_LT (nondot, base_len, "base of \"%s\" is too short", src);
        HEGEL_ASSERT_EQ (src[nondot], ascii_upper (name[i]),
                         "base character %zu of \"%s\"", nondot, src);
        nondot++;
      }
  HEGEL_ASSERT_EQ (base_len, nondot, "base of \"%s\" is too long", src);

  /* same name, same short name */
  memcpy (src_copy, shim.conv_src, sizeof (src_copy));
  ret2 = ksmbd_extract_shortname (&conn, name, shortname2);
  HEGEL_ASSERT_EQ (ret2, ret, "second call returned another length");
  HEGEL_ASSERT_STR_EQ (shim.conv_src, src_copy, "second call produced another name");
  HEGEL_ASSERT_BYTES_EQ (shortname2, shortname, (size_t) ret + 2);

  free (name);
  free (shortname);
  free (shortname2);
}

int
main (void)
{
  hegel_run_test_n (test_shortname_ascii, 3000);
  return 0;
}
