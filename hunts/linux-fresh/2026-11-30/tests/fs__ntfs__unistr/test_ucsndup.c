/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/ntfs/unistr.c  ntfs_ucsndup() (and the static ntfs_ucsnlen())
** Property:  the result is a fresh kmalloc block holding the units of @s up
**            to its first U+0000 or @maxlen, whichever comes first, followed
**            by one U+0000; @s is never read at or beyond @maxlen; when the
**            allocation fails the result is NULL and nothing stays
**            allocated.
** Contract:  fs/ntfs/unistr.c:431-446 (kernel-doc: "A maximum of @maxlen
**            Unicode characters are copied and a terminating (__le16)'\0'
**            ... is added.  This function never looks beyond @s +
**            @maxlen", "can be freed with kfree"); callers
**            fs/ntfs/attrib.c:3155 and 3179 pass an attribute name with its
**            on-disk name_length (not terminated) and kfree the copy.
** Inputs:    @s in a heap block of exactly @maxlen units (0..40), units
**            from {0, 1, 0x61, 0xffff, any}, so some names have a U+0000
**            inside and most have no terminator at all; one case in eight
**            fails the allocation.
** Would catch: a scan that reads s[maxlen] (ASan); an allocation of len
**            units instead of len + 1 (ASan on the terminator write); a
**            missing terminator (the allocator hands out 0xA5-filled
**            memory); a copy that continues past an embedded U+0000 while
**            the length was taken at it, or the reverse.
** Artifact risk: kmalloc is malloc of the exact size, garbage-filled
**            (common.h); nothing else stands in. */
#include "common.h"

static void test_ucsndup (hegel_testcase *tc)
{
  uint32_t  maxlen = (uint32_t) hegel_draw_int (tc, 0, 40);
  uint16_t *s = hegel_alloc (tc, ((size_t) maxlen + 1) * sizeof (uint16_t));
  bool      fail = hegel_draw_int (tc, 0, 7) == 7;
  uint32_t  i, len;
  __le16   *ks, *copy;

  for (i = 0; i < maxlen; i++) {
    switch (hegel_draw_int (tc, 0, 5)) {
    case 0:
    case 1:
      s[i] = 0x61;
      break;
    case 2:
      s[i] = 0x01;
      break;
    case 3:
      s[i] = 0xffff;
      break;
    case 4:
      s[i] = (uint16_t) hegel_draw_int (tc, 1, 0xffff);
      break;
    default:
      s[i] = 0;
      break;
    }
  }
  hunt_note_units (tc, "s", s, maxlen);

  for (len = 0; len < maxlen && s[len] != 0; len++)
    ;

  ks = hunt_exact_copy (s, maxlen * sizeof (uint16_t));

  HEGEL_ASSERT_EQ (hunt_nlive, 0, "allocations live before the call");
  hunt_alloc_reset (fail ? 0 : -1);
  copy = ntfs_ucsndup (ks, maxlen);
  hunt_alloc_reset (-1);

  if (fail) {
    HEGEL_ASSERT (copy == NULL, "ntfs_ucsndup returned a block although kmalloc failed");
    HEGEL_ASSERT_EQ (hunt_nlive, 0, "blocks left allocated after the failed call");
  } else {
    HEGEL_ASSERT (copy != NULL, "ntfs_ucsndup returned NULL although kmalloc succeeded");
    HEGEL_ASSERT_EQ (hunt_nlive, 1, "blocks allocated by one ntfs_ucsndup");
    HEGEL_ASSERT_BYTES_EQ (copy, s, len * sizeof (uint16_t), "the copied units, len=%u",
                           (unsigned) len);
    HEGEL_ASSERT_EQ (copy[len], 0, "terminator after %u units", (unsigned) len);
    kfree (copy);
    HEGEL_ASSERT_EQ (hunt_nlive, 0, "blocks left after kfree of the copy");
  }

  free (ks);
}

int main (void)
{
  hegel_run_test_n (test_ucsndup, 2000);
  return 0;
}
