/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/smb/server/smb_common.c  ksmbd_extract_shortname()
** Property:  for a file name that is valid UTF-8 (the connection charset),
**            (a) the short name handed to the UTF-16 converter is valid UTF-8
**            too, and (b) the returned length is the UTF-16 byte length of
**            that short name, i.e. what the converter writes before its
**            terminator.
** Contract:  kernel-doc smb_common.c:521-528 ("Return: shortname length");
**            caller smb2pdu.c:7311-7317 stores the return value as
**            FileNameLength of the UTF-16 string and sizes the response with
**            it.  connection.c:296 loads "utf8" as conn->local_nls, and the
**            converter (unicode.c:233 smb_strtoUTF16) emits one unit per
**            character below U+10000, two above, never one per byte.
** Inputs:    1..12 code points from ASCII letters, '.', U+0080..U+07FF,
**            U+0800..U+FFFF without surrogates, and U+10000..U+10FFFF,
**            encoded as UTF-8 (at most 48 bytes, a legal dentry name); the
**            first is never '.'.
** Would catch: (a) cutting the base after five BYTES, in the middle of a
**            multi-byte character; toupper () applied to single bytes with
**            the kernel's Latin-1 table (lib/ctype.c marks 0xe0..0xfe as
**            lowercase), which turns the lead bytes 0xe0..0xf4 of every
**            3- and 4-byte character into 0xc0..0xd4.  (b) a length computed
**            as strlen () * 2 of the multi-byte string.
** Artifact risk: expected red for any non-ASCII name if smb_common.c:553-594
**            is as read; (b) alone already fails for a single U+0080.  The
**            test does not run the real converter (smbConvertToUTF16 is the
**            recording stub of common.h): it checks what the function hands
**            to it and what it tells its caller, with a UTF-8 decoder written
**            here.  toupper is the kernel's own: lib/ctype.c is compiled in. */

#include "common.h"

/* Strict UTF-8 (RFC 3629): returns the number of UTF-16 units of s, or -1
** if s is not valid UTF-8. */
static long
utf8_utf16_units (const unsigned char * s, size_t len)
{
  long units = 0;
  size_t i = 0;

  while (i < len)
    {
      unsigned char c = s[i];
      uint32_t cp;
      size_t need, k;

      if (c < 0x80)
        {
          cp = c;
          need = 0;
        }
      else if (c >= 0xc2 && c <= 0xdf)
        {
          cp = c & 0x1f;
          need = 1;
        }
      else if (c >= 0xe0 && c <= 0xef)
        {
          cp = c & 0x0f;
          need = 2;
        }
      else if (c >= 0xf0 && c <= 0xf4)
        {
          cp = c & 0x07;
          need = 3;
        }
      else
        return -1;
      if (need && i + need >= len)
        return -1;                            /* cut short */
      for (k = 1; k <= need; k++)
        {
          if ((s[i + k] & 0xc0) != 0x80)
            return -1;
          cp = (cp << 6) | (s[i + k] & 0x3f);
        }
      if ((need == 2 && cp < 0x800) || (need == 3 && cp < 0x10000) || cp > 0x10ffff
          || (cp >= 0xd800 && cp <= 0xdfff))
        return -1;
      units += cp >= 0x10000 ? 2 : 1;
      i += need + 1;
    }
  return units;
}

static size_t
utf8_encode (uint32_t cp, unsigned char * out)
{
  if (cp < 0x80)
    {
      out[0] = (unsigned char) cp;
      return 1;
    }
  if (cp < 0x800)
    {
      out[0] = (unsigned char) (0xc0 | (cp >> 6));
      out[1] = (unsigned char) (0x80 | (cp & 0x3f));
      return 2;
    }
  if (cp < 0x10000)
    {
      out[0] = (unsigned char) (0xe0 | (cp >> 12));
      out[1] = (unsigned char) (0x80 | ((cp >> 6) & 0x3f));
      out[2] = (unsigned char) (0x80 | (cp & 0x3f));
      return 3;
    }
  out[0] = (unsigned char) (0xf0 | (cp >> 18));
  out[1] = (unsigned char) (0x80 | ((cp >> 12) & 0x3f));
  out[2] = (unsigned char) (0x80 | ((cp >> 6) & 0x3f));
  out[3] = (unsigned char) (0x80 | (cp & 0x3f));
  return 4;
}

static uint32_t
draw_codepoint (hegel_testcase * tc, bool allow_dot)
{
  uint32_t cp;

  switch (hegel_draw_int (tc, 0, 4))
    {
    case 0:
      return (uint32_t) hegel_draw_int (tc, 'a', 'z');
    case 1:
      return (uint32_t) hegel_draw_int (tc, 0x80, 0x7ff);
    case 2:
      cp = (uint32_t) hegel_draw_int (tc, 0x800, 0xffff);
      return (cp >= 0xd800 && cp <= 0xdfff) ? 0x4e2d : cp;
    case 3:
      return (uint32_t) hegel_draw_int (tc, 0x10000, 0x10ffff);
    default:
      return allow_dot ? '.' : 'a';
    }
}

static void
test_shortname_utf8 (hegel_testcase * tc)
{
  struct ksmbd_conn conn;
  unsigned char encoded[12 * 4];
  char * name, * shortname;
  size_t len = 0, i;
  int ncp, ret;
  long units;
  char note[200], hex[3 * 64 + 1];

  shim_reset ();
  ncp = hegel_draw_int (tc, 1, 12);
  for (i = 0; i < (size_t) ncp; i++)
    len += utf8_encode (draw_codepoint (tc, i > 0), encoded + len);

  HEGEL_ASSERT (utf8_utf16_units (encoded, len) > 0, "generator produced invalid UTF-8");

  name = malloc (len + 1);
  /* room for the converter stub's one unit per byte: this test is about
  ** what the function passes and returns, not about the output buffer */
  shortname = malloc (2 * sizeof (shim.conv_src));
  if (!name || !shortname)
    hegel_health_fail ("out of memory");
  memcpy (name, encoded, len);
  name[len] = '\0';

  hex[0] = '\0';
  for (i = 0; i < len; i++)
    snprintf (hex + 3 * i, 4, "%02x ", encoded[i]);
  snprintf (note, sizeof (note), "long name, %d code points, UTF-8 bytes: %s", ncp, hex);
  hegel_note (tc, note);

  memset (&conn, 0, sizeof (conn));
  conn.local_nls = SHIM_NLS;

  ret = ksmbd_extract_shortname (&conn, name, shortname);

  HEGEL_ASSERT_EQ (shim.conv_calls, 1);
  HEGEL_ASSERT (!shim.conv_src_unterminated, "the short name is not NUL-terminated");

  hex[0] = '\0';
  for (i = 0; i < shim.conv_src_len; i++)
    snprintf (hex + 3 * i, 4, "%02x ", (unsigned char) shim.conv_src[i]);

  units = utf8_utf16_units ((const unsigned char *) shim.conv_src, shim.conv_src_len);
  HEGEL_ASSERT (units >= 0,
                "a valid UTF-8 long name gave a short name that is not valid UTF-8: %s", hex);
  HEGEL_ASSERT_EQ (ret, 2 * units,
                   "returned length vs UTF-16 bytes of the short name (UTF-8: %s)", hex);

  free (name);
  free (shortname);
}

int
main (void)
{
  hegel_run_test_n (test_shortname_utf8, 2000);
  return 0;
}
