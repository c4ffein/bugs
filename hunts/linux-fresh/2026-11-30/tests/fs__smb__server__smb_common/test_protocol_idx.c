/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/smb/server/smb_common.c  ksmbd_lookup_protocol_idx()
** Property:  (1) each of the five protocol names maps to its own index;
**            (2) a string that is not one of the five names maps to -1.
** Contract:  callers transport_ipc.c:377-386: "min protocol" / "max protocol"
**            from ksmbd.mountd are stored in server_conf whenever the result
**            is >= 0, so a non-negative result means "this names a protocol",
**            and -1 is the only way a typo keeps the default.  The names and
**            indices are the tables at smb_common.c:34-74 and
**            smb_common.h:21-28.
** Inputs:    (1) a name, in an exact-size heap copy.  (2) a non-empty string
**            of at most 15 bytes (the netlink field is char[16], and the
**            callers skip an empty one): a proper prefix of a name, a name
**            with a suffix, a name with one character replaced, or arbitrary
**            printable ASCII.
** Would catch: (1) a table entry with the wrong index, a lookup that returns
**            the table position instead of the protocol index.  (2) prefix
**            matching: strncmp bounded by the length of the INPUT accepts
**            every prefix of a name ("SMB3" would select SMB3_11, "S" the
**            SMB2_22 wildcard).
** Artifact risk: (2) is expected red if smb_common.c:128/138 really compare
**            only strlen (str) bytes.  Whether upstream calls that a bug
**            depends on how much it trusts ksmbd.mountd to validate the two
**            strings; the test states the stricter reading. */

#include "common.h"

static const struct {
  const char * name;
  int idx;
} protocols[] = {
  { "SMB2_10", 2 },
  { "SMB2_22", 3 },     /* the multi-protocol wildcard, SMB2X_PROT */
  { "SMB3_00", 4 },
  { "SMB3_02", 5 },
  { "SMB3_11", 6 },
};
#define N_PROTOCOLS ((int) (sizeof (protocols) / sizeof (protocols[0])))

static bool
is_protocol_name (const char * s)
{
  int i;

  for (i = 0; i < N_PROTOCOLS; i++)
    if (strcmp (s, protocols[i].name) == 0)
      return true;
  return false;
}

/* The lookup takes a mutable char *: give it a heap copy of exactly the
** string, so ASan sees a read past the terminator. */
static int
lookup (const char * s)
{
  size_t len = strlen (s);
  char * copy = malloc (len + 1);
  int idx;

  if (!copy)
    hegel_health_fail ("out of memory");
  memcpy (copy, s, len + 1);
  idx = ksmbd_lookup_protocol_idx (copy);
  HEGEL_ASSERT_BYTES_EQ (copy, s, len + 1);
  free (copy);
  return idx;
}

static void
test_names_map_to_their_index (hegel_testcase * tc)
{
  int i = hegel_draw_int (tc, 0, N_PROTOCOLS - 1);

  shim_reset ();
  HEGEL_ASSERT_EQ (lookup (protocols[i].name), protocols[i].idx, "\"%s\"", protocols[i].name);
}

static void
test_other_strings_are_rejected (hegel_testcase * tc)
{
  char s[16];
  const char * base = protocols[hegel_draw_int (tc, 0, N_PROTOCOLS - 1)].name;
  int kind = hegel_draw_int (tc, 0, 3);
  int len, i, idx;
  char note[64];

  shim_reset ();
  memset (s, 0, sizeof (s));
  if (kind == 0)
    {
      len = hegel_draw_int (tc, 1, (int) strlen (base) - 1);       /* proper prefix */
      memcpy (s, base, (size_t) len);
    }
  else if (kind == 1)
    {
      int extra = hegel_draw_int (tc, 1, 8);                        /* name + suffix */

      strcpy (s, base);
      len = (int) strlen (base);
      for (i = 0; i < extra; i++)
        s[len + i] = (char) hegel_draw_int (tc, 0x20, 0x7e);
    }
  else if (kind == 2)
    {
      int at = hegel_draw_int (tc, 0, (int) strlen (base) - 1);    /* one character replaced */

      strcpy (s, base);
      s[at] = (char) hegel_draw_int (tc, 0x20, 0x7e);
    }
  else
    {
      len = hegel_draw_int (tc, 1, 15);                             /* anything printable */
      for (i = 0; i < len; i++)
        s[i] = (char) hegel_draw_int (tc, 0x20, 0x7e);
    }
  hegel_assume (tc, !is_protocol_name (s));

  snprintf (note, sizeof (note), "input \"%s\"", s);
  hegel_note (tc, note);

  idx = lookup (s);
  HEGEL_ASSERT_EQ (idx, -1, "\"%s\" is not a protocol name but was accepted", s);
}

int
main (void)
{
  int rc = 0;

  rc |= hegel_run_test_result_n (test_names_map_to_their_index, 200);
  rc |= hegel_run_test_result_n (test_other_strings_are_rejected, 2000);
  return rc;
}
