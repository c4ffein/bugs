/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/string.c  memmove(), memcpy()  (the generic C versions)
** Property:  memmove (dest, src, count) inside one buffer leaves the buffer
**            as if the count source bytes had first been copied aside:
**            dest[0..count) holds the old src[0..count), every other byte is
**            unchanged — for any overlap, in either direction.  memcpy
**            between two separate buffers copies exactly count bytes.  Both
**            return dest and touch nothing outside the buffers (ASan, canary)
** Contract:  lib/string.c:616 kernel-doc ("Unlike memcpy(), memmove() copes
**            with overlapping areas"), :594 (memcpy); the C standard's
**            functions of the same names, which callers assume
** Inputs:    a buffer of 0..96 arbitrary bytes, count 0..its size (edges
**            around 8 and 16), source and destination offsets anywhere that
**            fits (equal, overlapping forward, overlapping backward,
**            disjoint); memcpy: count 0..80, every alignment
** Would catch: the wrong copy direction for dest > src (source bytes
**            overwritten before they are read); a backward copy that starts
**            one byte off; an off-by-one in count
** Artifact risk: none known */
#include "common.h"

static void prop_memmove_memcpy (hegel_testcase *tc)
{
  size_t   size = hegel_draw_usize (tc, 0, 96);
  hunt_buf b = hunt_buf_new (size, hunt_draw_off (tc));
  size_t   count, s_off, d_off, n;
  long     d;
  void *   r;
  char     note[120];

  hunt_draw_raw (tc, b.p, size);
  count = hunt_draw_len (tc, size);
  s_off = hegel_draw_usize (tc, 0, size - count);
  d_off = hegel_draw_usize (tc, 0, size - count);
  n = hunt_draw_len (tc, 80);

  /* The model: the same buffer, the move done through a copy set aside. */
  unsigned char *want = hegel_alloc (tc, size + 1);
  unsigned char *aside = hegel_alloc (tc, count + 1);
  for (size_t i = 0; i < size; i++)
    want[i] = (unsigned char) b.p[i];
  for (size_t i = 0; i < count; i++)
    aside[i] = (unsigned char) b.p[s_off + i];
  for (size_t i = 0; i < count; i++)
    want[d_off + i] = aside[i];

  snprintf (note, sizeof (note), "memmove: buffer of %zu, src at %zu, dest at %zu, count %zu",
            size, s_off, d_off, count);
  hegel_note (tc, note);

  r = k_memmove (b.p + d_off, b.p + s_off, count);
  HEGEL_ASSERT (r == (void *) (b.p + d_off), "memmove did not return dest");
  d = hunt_first_diff (b.p, want, size);
  HEGEL_ASSERT (d < 0,
                "after memmove (buf + %zu, buf + %zu, %zu) byte %ld of the buffer is 0x%02x, "
                "want 0x%02x", d_off, s_off, count, d,
                d < 0 ? 0u : (unsigned) (unsigned char) b.p[d], d < 0 ? 0u : (unsigned) want[d]);
  hunt_buf_free (&b);

  /* memcpy between two separate exact-size buffers. */
  hunt_buf src = hunt_buf_new (n, hunt_draw_off (tc));
  hunt_buf dst = hunt_buf_new (n, hunt_draw_off (tc));
  hunt_draw_raw (tc, src.p, n);
  for (size_t i = 0; i < n; i++)
    dst.p[i] = (char) ~src.p[i];
  r = k_memcpy (dst.p, src.p, n);
  HEGEL_ASSERT (r == (void *) dst.p, "memcpy did not return dest");
  d = hunt_first_diff (dst.p, src.p, n);
  HEGEL_ASSERT (d < 0, "after memcpy of %zu bytes, byte %ld differs", n, d);
  hunt_buf_free (&src);
  hunt_buf_free (&dst);
}

int main (void)
{
  hegel_run_test_n (prop_memmove_memcpy, 3000);
  return 0;
}
