/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ntfs/unistr.c  ntfs_ucstonls() and ntfs_nlstoucs() together
** Property:  the two conversions are inverses on the names both accept.
**            (utf8) disk -> user -> disk: a well-formed UTF-16 name of
**            1..255 units, converted with ntfs_ucstonls and back with
**            ntfs_nlstoucs (limit NTFS_MAX_NAME_LEN), is the same units;
**            user -> disk -> user: its UTF-8, converted to units and back,
**            is the same bytes.
**            (latin1) the same two directions with the built-in ISO 8859-1
**            table, for names of 0..255 units in U+0001..U+00FF.
** Contract:  readdir shows a name with ntfs_ucstonls (fs/ntfs/dir.c:628)
**            and the lookup that follows converts what userspace sends back
**            with ntfs_nlstoucs (fs/ntfs/namei.c:207) and searches the index
**            for those units (dir.c:153): a name that does not survive the
**            round trip is listed but cannot be opened.  Create goes the
**            other way (namei.c:812) and must read back as typed.
** Inputs:    names drawn as scalar values (no U+0000, no lone surrogates:
**            utf16s_to_utf8s drops those by design), short or within 5 of
**            255 units; every buffer handed to the kernel code is a heap
**            block of exactly the stated length.
** Would catch: an encoder / decoder disagreement on a surrogate pair or on
**            a 3-byte boundary value; a result length that is off by the
**            terminator, which the second conversion would then consume or
**            miss; a name at the 255-unit limit refused on the way back.
** Artifact risk: none known.  No model here: the property compares the
**            kernel code with itself in the two directions, so it also
**            cross-checks the encoders the other tests use as models. */
#include "common.h"

static void test_roundtrip_utf8 (hegel_testcase *tc)
{
  int              want16 = hegel_draw_bool (tc) ? hegel_draw_int (tc, 250, 255)
                                                 : hegel_draw_int (tc, 1, 24);
  struct hunt_text t = hunt_draw_text_units (tc, want16);
  __le16          *disk, *back = NULL, *uni = NULL;
  char            *typed;
  unsigned char   *shown = NULL, *echoed = NULL;
  int              r, n;

  hegel_assume (tc, t.n16 >= 1 && t.n16 <= NTFS_MAX_NAME_LEN);
  hunt_note_units (tc, "name", t.utf16, (uint32_t) t.n16);

  disk = hunt_exact_copy (t.utf16, (size_t) t.n16 * sizeof (uint16_t));
  typed = hunt_exact_copy (t.utf8, (size_t) t.n8);
  HEGEL_ASSERT_EQ (hunt_nlive, 0, "allocations live before the calls");
  hunt_alloc_reset (-1);

  /* disk -> user -> disk */
  r = ntfs_ucstonls (&hunt_vol_utf8, disk, t.n16, &shown, 0);
  HEGEL_ASSERT (r >= 0 && shown != NULL, "ntfs_ucstonls failed with %d on a well-formed name", r);
  n = ntfs_nlstoucs (&hunt_vol_utf8, (const char *) shown, r, &back, NTFS_MAX_NAME_LEN);
  HEGEL_ASSERT_EQ (n, t.n16, "units after disk -> user -> disk (%d bytes in between)", r);
  HEGEL_ASSERT_BYTES_EQ (back, disk, (size_t) t.n16 * sizeof (uint16_t), "the name read back");
  kfree (shown);
  hunt_free_uname (back, NTFS_MAX_NAME_LEN);

  /* user -> disk -> user */
  n = ntfs_nlstoucs (&hunt_vol_utf8, typed, t.n8, &uni, NTFS_MAX_NAME_LEN);
  HEGEL_ASSERT (n >= 0 && uni != NULL, "ntfs_nlstoucs failed with %d on well-formed UTF-8", n);
  r = ntfs_ucstonls (&hunt_vol_utf8, uni, n, &echoed, 0);
  HEGEL_ASSERT_EQ (r, t.n8, "bytes after user -> disk -> user (%d units in between)", n);
  HEGEL_ASSERT_BYTES_EQ (echoed, typed, (size_t) t.n8, "the name read back");
  kfree (echoed);
  hunt_free_uname (uni, NTFS_MAX_NAME_LEN);

  HEGEL_ASSERT_EQ (hunt_nlive, 0, "blocks left after freeing all four results");
  free (disk);
  free (typed);
}

static void test_roundtrip_latin1 (hegel_testcase *tc)
{
  int            len = hegel_draw_bool (tc) ? hegel_draw_int (tc, 250, 255)
                                            : hegel_draw_int (tc, 0, 24);
  int            npat = hegel_draw_int (tc, 1, 4);
  uint8_t        pat[4];
  uint16_t      *u = hegel_alloc (tc, ((size_t) len + 1) * sizeof (uint16_t));
  uint8_t       *b = hegel_alloc (tc, (size_t) len + 1);
  __le16        *disk, *back = NULL, *uni = NULL;
  char          *typed;
  unsigned char *shown = NULL, *echoed = NULL;
  int            i, r, n;

  for (i = 0; i < npat; i++)
    pat[i] = (uint8_t) hegel_draw_int (tc, 0x01, 0xff);
  for (i = 0; i < len; i++) {
    b[i] = pat[i % npat];
    u[i] = b[i];
  }
  hunt_note_units (tc, "name", u, (uint32_t) len);

  disk = hunt_exact_copy (u, (size_t) len * sizeof (uint16_t));
  typed = hunt_exact_copy (b, (size_t) len);
  HEGEL_ASSERT_EQ (hunt_nlive, 0, "allocations live before the calls");
  hunt_alloc_reset (-1);

  /* disk -> user -> disk */
  r = ntfs_ucstonls (&hunt_vol_latin1, disk, len, &shown, 0);
  HEGEL_ASSERT (r >= 0 && shown != NULL, "ntfs_ucstonls failed with %d on a Latin-1 name", r);
  n = ntfs_nlstoucs (&hunt_vol_latin1, (const char *) shown, r, &back, NTFS_MAX_NAME_LEN);
  HEGEL_ASSERT_EQ (n, len, "units after disk -> user -> disk (%d bytes in between)", r);
  HEGEL_ASSERT_BYTES_EQ (back, disk, (size_t) len * sizeof (uint16_t), "the name read back");
  kfree (shown);
  hunt_free_uname (back, NTFS_MAX_NAME_LEN);

  /* user -> disk -> user */
  n = ntfs_nlstoucs (&hunt_vol_latin1, typed, len, &uni, NTFS_MAX_NAME_LEN);
  HEGEL_ASSERT (n >= 0 && uni != NULL, "ntfs_nlstoucs failed with %d on Latin-1 bytes", n);
  r = ntfs_ucstonls (&hunt_vol_latin1, uni, n, &echoed, 0);
  HEGEL_ASSERT_EQ (r, len, "bytes after user -> disk -> user (%d units in between)", n);
  HEGEL_ASSERT_BYTES_EQ (echoed, typed, (size_t) len, "the name read back");
  kfree (echoed);
  hunt_free_uname (uni, NTFS_MAX_NAME_LEN);

  HEGEL_ASSERT_EQ (hunt_nlive, 0, "blocks left after freeing all four results");
  free (disk);
  free (typed);
}

int main (void)
{
  /* Two runs in one binary (run 1 and run 2 in a reproduce line). */
  int rc = hegel_run_test_result_n (test_roundtrip_utf8, 1500);

  rc |= hegel_run_test_result_n (test_roundtrip_latin1, 1500);
  return rc;
}
