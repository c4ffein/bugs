/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/smb/server/smb_common.c  ksmbd_extract_shortname()
** Property:  the function returns 0 (no short name) for "." and ".." and for
**            nothing else: a file whose name merely starts with a dot
**            (".bashrc", ".config.json") gets a non-empty short name.
** Contract:  kernel-doc smb_common.c:528: "Return: shortname length or 0
**            when source long name is '.' or '..'".  The body agrees with the
**            doc further down: smb_common.c:548-549 gives a name that starts
**            with a dot the extension "___", and 565-568 skip the leading dot
**            before building the base - code that can only run for a
**            dot-leading name.  Caller smb2pdu.c:7311 sends the result as
**            FileAlternateNameInformation.
** Inputs:    "." and ".." themselves; otherwise a dot followed by 1..40
**            printable ASCII characters (no '/'), not all of the name being
**            "..": hidden files as every Unix home directory has them.
** Would catch: an early return that tests only the first character
**            (smb_common.c:542 reads `*p == '.' || !strcmp (p, "..")`),
**            which makes the dot-file handling below it unreachable and
**            answers every hidden file with an empty alternate name.
** Artifact risk: expected red if line 542 is as read.  If upstream decides
**            hidden files are meant to have no short name, the kernel-doc
**            and the dead code are what is wrong; either way the function
**            and its documentation disagree.  ASCII only, so the stub
**            converter of common.h is exact. */

#include "common.h"

static void
test_shortname_dotfiles (hegel_testcase * tc)
{
  struct ksmbd_conn conn;
  char * name, * shortname;
  size_t len, i;
  int which, ret;
  char note[96];

  shim_reset ();
  which = hegel_draw_int (tc, 0, 9);          /* 0: ".", 1: "..", else a dot file */
  if (which == 0)
    len = 1;
  else if (which == 1)
    len = 2;
  else
    len = 1 + (size_t) hegel_draw_int (tc, 1, 40);

  name = malloc (len + 1);
  shortname = malloc (26);                    /* 12 characters and a terminator, UTF-16 */
  if (!name || !shortname)
    hegel_health_fail ("out of memory");
  memset (name, '.', len);
  name[len] = '\0';
  if (which > 1)
    {
      for (i = 1; i < len; i++)
        {
          char c = (char) hegel_draw_int (tc, 0x20, 0x7e);

          name[i] = c == '/' ? '_' : c;
        }
      hegel_assume (tc, strcmp (name, "..") != 0);
    }
  memset (shortname, 0xaa, 26);

  snprintf (note, sizeof (note), "long name: \"%s\"", name);
  hegel_note (tc, note);

  memset (&conn, 0, sizeof (conn));
  conn.local_nls = SHIM_NLS;

  ret = ksmbd_extract_shortname (&conn, name, shortname);

  if (which <= 1)
    {
      HEGEL_ASSERT_EQ (ret, 0, "\"%s\" has no short name", name);
      HEGEL_ASSERT_EQ (shim.conv_calls, 0, "\"%s\" was converted", name);
    }
  else
    {
      HEGEL_ASSERT_GT (ret, 0, "no short name for \"%s\": only \".\" and \"..\" have none", name);
      HEGEL_ASSERT_EQ (shim.conv_calls, 1);
      HEGEL_ASSERT_LE (shim.conv_src_len, 12, "short name \"%s\" is not 8.3", shim.conv_src);
      HEGEL_ASSERT_EQ (ret, 2 * shim.conv_src_len);
    }

  free (name);
  free (shortname);
}

int
main (void)
{
  hegel_run_test_n (test_shortname_dotfiles, 1000);
  return 0;
}
