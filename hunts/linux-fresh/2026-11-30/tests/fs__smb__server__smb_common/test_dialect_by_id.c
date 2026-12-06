/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/smb/server/smb_common.c  ksmbd_lookup_dialect_by_id(),
**            supported_protocol() (static)
** Property:  the result is the greatest dialect of cli_dialects[0..count)
**            that ksmbd implements and the [min, max] protocol window admits,
**            0xffff when there is none; it does not depend on the order of the
**            list; and exactly count 16-bit entries are read.
** Contract:  MS-SMB2 3.3.5.4 and 3.3.5.15.12; caller smb2pdu.c:11477
**            (FSCTL_VALIDATE_NEGOTIATE_INFO) compares the result with the
**            dialect negotiated earlier from the same list, so the function
**            must be a pure function of the set of dialects; caller
**            smb_common.c:308 passes the array straight from the wire.
** Inputs:    count 0..32 (0 is legal on the wire: the callers only bound it
**            from above), entries from the known ids or any u16, in an
**            exact-size heap array; min/max protocol any configurable pair.
** Would catch: an off-by-one in the count loop (ASan: the array has exactly
**            count entries); first-match instead of greatest; a missing
**            le16 conversion; the min/max window applied to the wrong index.
** Artifact risk: none known. */

#include "common.h"

static const unsigned known_ids[] = { 0x0202, 0x0210, 0x02ff, 0x0300, 0x0302, 0x0311 };

static void
test_dialect_by_id (hegel_testcase * tc)
{
  size_t n, i;
  uint8_t * model_view;
  __le16 * list, * reversed;
  int got, got_reversed;
  unsigned expected;
  char note[96];

  shim_reset ();
  shim_draw_server_conf (tc);

  n = (size_t) hegel_draw_int (tc, 0, 32);
  /* exactly n entries each: malloc (0) is a valid zero-size block under ASan */
  list = malloc (n * sizeof (__le16));
  reversed = malloc (n * sizeof (__le16));
  model_view = hegel_alloc (tc, 2 * n + 1);
  if (n && (!list || !reversed))
    hegel_health_fail ("out of memory");

  for (i = 0; i < n; i++)
    {
      unsigned id = hegel_draw_bool (tc) ? known_ids[hegel_draw_int (tc, 0, 5)]
                                         : (unsigned) hegel_draw_int (tc, 0, 0xffff);

      shim_put_le16 (model_view + 2 * i, id);
      shim_put_le16 ((uint8_t *) &list[i], id);
      shim_put_le16 ((uint8_t *) &reversed[n - 1 - i], id);
    }

  snprintf (note, sizeof (note), "count=%zu min=%d max=%d",
            n, server_conf.min_protocol, server_conf.max_protocol);
  hegel_note (tc, note);

  expected = model_best_smb2_dialect (model_view, n);
  got = ksmbd_lookup_dialect_by_id (list, cpu_to_le16 (n));
  got_reversed = ksmbd_lookup_dialect_by_id (reversed, cpu_to_le16 (n));

  HEGEL_ASSERT_EQ (got, expected, "greatest admitted dialect of %zu entries", n);
  HEGEL_ASSERT_EQ (got_reversed, got, "the same dialects in reverse order");

  free (list);
  free (reversed);
}

int
main (void)
{
  hegel_run_test_n (test_dialect_by_id, 2000);
  return 0;
}
