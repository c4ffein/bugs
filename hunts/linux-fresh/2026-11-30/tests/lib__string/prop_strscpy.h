/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** The sized_strscpy() properties, shared by the test_strscpy_*.c files: each
** of those picks one kernel configuration (HUNT_CONFIG, see common.h),
** includes common.h, then this file.
**
**   prop_strscpy        the documented outcome, on heap buffers of exact size
**   prop_strscpy_guard  the same, with the source ending right before an
**                       inaccessible page (HUNT_CONFIG 1 and 2 only: with
**                       CONFIG_DCACHE_WORD_ACCESS the kernel reads across
**                       the page end and relies on an exception fixup that
**                       userspace does not have)
*/
#ifndef HUNT_PROP_STRSCPY_H
#define HUNT_PROP_STRSCPY_H

/* count: half of the time len, len + 1 or len + 2 (truncated by one, exact
** fit, one byte to spare), otherwise anything from 0 to well past len. */
static size_t strscpy_draw_count (hegel_testcase *tc, size_t len, size_t spare)
{
  if (hegel_draw_bool (tc))
    return len + (size_t) hegel_draw_int (tc, 0, 2);
  return hegel_draw_usize (tc, 0, len + spare);
}

static void prop_strscpy (hegel_testcase *tc)
{
  size_t  len = hunt_draw_len (tc, 80);
  size_t  soff = hunt_draw_off_aligned (tc);    /* every src alignment, half word-aligned */
  size_t  doff = hunt_draw_off_aligned (tc);    /* every dest alignment, half word-aligned */
  size_t  count = strscpy_draw_count (tc, len, 24);
  bool    small_alphabet = hegel_draw_bool (tc);
  char    note[160];
  ssize_t ret;

  hunt_src src = hunt_src_new (len, soff);
  hunt_draw_chars (tc, src.s, len, small_alphabet);
  hunt_src_seal (&src);

  hunt_buf dst = hunt_buf_new (count, doff);
  memset (dst.p, HUNT_DEST_FILL, count);

  snprintf (note, sizeof (note), "sized_strscpy: len=%zu count=%zu src%%8=%u dest%%8=%u",
            len, count, (unsigned) ((uintptr_t) src.s & 7), (unsigned) ((uintptr_t) dst.p & 7));
  hegel_note (tc, note);

  ret = k_sized_strscpy (dst.p, src.s, count);

  hunt_strscpy_verify (dst.p, src.s, len, count, ret);
  hunt_buf_free (&dst);
  hunt_src_free (&src);
}

#if HUNT_CONFIG != 3

static void prop_strscpy_guard (hegel_testcase *tc)
{
  size_t  pg = (size_t) sysconf (_SC_PAGESIZE);
  size_t  tail = (size_t) hegel_draw_int (tc, 0, 9);    /* readable bytes after the NUL */
  bool    crossing = hegel_draw_bool (tc);              /* string spans two pages */
  size_t  len = crossing ? hegel_draw_usize (tc, pg - 24, pg + 24) : hunt_draw_len (tc, 48);
  size_t  seed = (size_t) hegel_draw_int (tc, 0, 254);
  size_t  doff = hunt_draw_off_aligned (tc);
  size_t  count = strscpy_draw_count (tc, len, 64);
  char    note[200];
  ssize_t ret;

  /* Two readable pages, then one that faults on any access. */
  unsigned char *map = mmap (NULL, 3 * pg, PROT_READ | PROT_WRITE,
                             MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (map == MAP_FAILED)
    hegel_health_fail ("mmap failed");
  if (mprotect (map + 2 * pg, pg, PROT_NONE) != 0)
    hegel_health_fail ("mprotect failed");

  char *src = (char *) map + 2 * pg - tail - 1 - len;
  for (size_t i = 0; i < len; i++)
    src[i] = (char) (1 + (i * 7 + seed) % 255);         /* never NUL */
  src[len] = '\0';
  memset (src + len + 1, HUNT_SRC_TAIL, tail);

  hunt_buf dst = hunt_buf_new (count, doff);
  memset (dst.p, HUNT_DEST_FILL, count);

  snprintf (note, sizeof (note),
            "sized_strscpy: len=%zu count=%zu, %zu readable byte(s) after the NUL then an "
            "inaccessible page; src%%8=%u dest%%8=%u",
            len, count, tail, (unsigned) ((uintptr_t) src & 7), (unsigned) ((uintptr_t) dst.p & 7));
  hegel_note (tc, note);

  ret = k_sized_strscpy (dst.p, src, count);            /* a fault here is the finding */

  hunt_strscpy_verify (dst.p, src, len, count, ret);
  hunt_buf_free (&dst);
  munmap (map, 3 * pg);
}

#endif /* HUNT_CONFIG != 3 */

#endif /* HUNT_PROP_STRSCPY_H */
