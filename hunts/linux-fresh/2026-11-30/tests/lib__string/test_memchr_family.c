/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/string.c  memchr_inv(), memchr(), memscan()
** Property:  on a buffer of n bytes and a byte value c (only the low 8 bits
**            of the int argument count):
**              memchr_inv -> the first byte that is not c, NULL if all are c
**              memchr     -> the first byte that is c, NULL if none is
**              memscan    -> the first byte that is c, buffer + n if none is
**            and none of them reads the byte at buffer + n (ASan, exact size)
** Contract:  lib/string.c:811 ("returns the address of the first character
**            other than @c, or %NULL if the whole buffer contains just @c"),
**            :778 (memchr), :703 (memscan: "or 1 byte past the area if @c is
**            not found").  Callers: mm/slub.c:1375 reports the byte
**            memchr_inv returns as the first corrupted one;
**            fs/ext4/ioctl.c:905 rejects a request when a reserved field is
**            not all zero; net/bluetooth/hidp/core.c:203 compares memscan's
**            result with the end of the area
** Inputs:    n 0..80 (edges around 8 and 16; memchr_inv switches to words
**            above 16), the buffer filled with one byte then 0..3 bytes
**            replaced (half of them by a value one bit away from the fill),
**            every alignment of the start, c = the fill or any byte, passed
**            as 0..255, sign-extended or with bits above bit 7 set
** Would catch: memchr_inv returning the start of the differing word instead
**            of the byte; a wrong byte pattern in value64; the unaligned
**            prefix or the tail after the last whole word skipped or
**            over-read; an int argument compared without truncation
** Artifact risk: none known */
#include "common.h"

static void prop_memchr_family (hegel_testcase *tc)
{
  size_t   n = hunt_draw_len (tc, 80);
  hunt_buf b = hunt_buf_new (n, hunt_draw_off (tc));
  int      fill = hegel_draw_int (tc, 0, 255);
  int      nmut = n > 0 ? hegel_draw_int (tc, 0, 3) : 0;
  int      c, c_arg;
  long     first_eq = -1, first_ne = -1, got;
  void *   r;
  char     note[120];

  memset (b.p, fill, n);
  for (int m = 0; m < nmut; m++) {
    size_t pos = hegel_draw_usize (tc, 0, n - 1);
    if (hegel_draw_bool (tc))
      b.p[pos] = (char) (fill ^ (1 << hegel_draw_int (tc, 0, 7)));
    else
      b.p[pos] = (char) hegel_draw_int (tc, 0, 255);
  }

  c = hegel_draw_bool (tc) ? fill : hegel_draw_int (tc, 0, 255);
  switch (hegel_draw_int (tc, 0, 2)) {
  case 0:  c_arg = c; break;                            /* 0..255 */
  case 1:  c_arg = (int) (signed char) c; break;        /* as a plain char promotes */
  default: c_arg = c | (hegel_draw_int (tc, 1, 0x7fff) << 8); break;
  }

  for (size_t i = 0; i < n; i++) {
    if ((unsigned char) b.p[i] == c && first_eq < 0)
      first_eq = (long) i;
    if ((unsigned char) b.p[i] != c && first_ne < 0)
      first_ne = (long) i;
  }

  snprintf (note, sizeof (note), "n=%zu start%%8=%u fill=0x%02x c=0x%02x passed as %d",
            n, (unsigned) ((uintptr_t) b.p & 7), fill, c, c_arg);
  hegel_note (tc, note);

  r = k_memchr_inv (b.p, c_arg, n);
  got = r ? (long) ((char *) r - b.p) : -1;
  HEGEL_ASSERT (got == first_ne,
                "memchr_inv returned offset %ld, the first byte other than 0x%02x is at %ld "
                "(-1: none) of %zu", got, c, first_ne, n);

  r = k_memchr (b.p, c_arg, n);
  got = r ? (long) ((char *) r - b.p) : -1;
  HEGEL_ASSERT (got == first_eq,
                "memchr returned offset %ld, the first 0x%02x is at %ld (-1: none) of %zu",
                got, c, first_eq, n);

  r = k_memscan (b.p, c_arg, n);
  HEGEL_ASSERT (r != NULL, "memscan returned NULL (n=%zu)", n);
  got = (long) ((char *) r - b.p);
  HEGEL_ASSERT (got == (first_eq < 0 ? (long) n : first_eq),
                "memscan returned offset %ld, the first 0x%02x is at %ld (-1: none, "
                "then %zu is expected)", got, c, first_eq, n);

  hunt_buf_free (&b);
}

int main (void)
{
  hegel_run_test_n (prop_memchr_family, 3000);
  return 0;
}
