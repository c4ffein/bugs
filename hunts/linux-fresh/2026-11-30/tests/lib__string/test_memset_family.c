/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/string.c  memset(), memset16(), memset32(), memset64()
**            (the generic C versions: x86-64 has its own, most other
**            architectures use these)
** Property:  memset (s, c, n) sets exactly the n bytes at s to (unsigned
**            char) c; memsetN (s, v, count) sets exactly count N-bit values
**            at s to v — count is a number of values, not of bytes.  Each
**            returns s, writes nothing before s (canary) and nothing after
**            the area (ASan, exact-size buffer)
** Contract:  lib/string.c:508, :528, :550, :572 kernel-doc ("@count is the
**            number of uint16_ts to store, not the number of bytes");
**            lib/tests/string_kunit.c:34-119 checks the same for a few fixed
**            sizes; include/linux/string.h:232 memset_l / memset_p are built
**            on memset32 / memset64
** Inputs:    n 0..80 bytes, count 0..24 values, any fill value, the byte
**            buffer at every alignment, the value buffers aligned to 8 (their
**            type's alignment or better, as callers pass arrays of that type)
** Would catch: count taken as bytes (short fill) or the reverse (overrun); a
**            value truncated to its low byte; a loop that stops one short
** Artifact risk: none known.  The compiler may turn the kernel's fill loops
**            into calls to libc memset at higher optimization levels; at the
**            Makefile's -O1 it does not, and the property is the same */
#include "common.h"

static void prop_memset_family (hegel_testcase *tc)
{
  size_t   n = hunt_draw_len (tc, 80);
  size_t   boff = hunt_draw_off (tc);
  int      c = hegel_draw_int (tc, -128, 255);
  size_t   count = (size_t) hegel_draw_int (tc, 0, 24);
  size_t   voff = hegel_draw_bool (tc) ? 8 : 16;
  uint16_t v16 = (uint16_t) hegel_draw_u64 (tc, 0, UINT16_MAX);
  uint32_t v32 = (uint32_t) hegel_draw_u64 (tc, 0, UINT32_MAX);
  uint64_t v64 = hegel_draw_u64 (tc, 0, UINT64_MAX);
  void *   r;

  /* memset */
  hunt_buf b = hunt_buf_new (n, boff);
  memset (b.p, (unsigned char) ~c, n);
  r = k_memset (b.p, c, n);
  HEGEL_ASSERT (r == (void *) b.p, "memset did not return its first argument");
  for (size_t i = 0; i < n; i++)
    HEGEL_ASSERT ((unsigned char) b.p[i] == (unsigned char) c,
                  "memset (s, %d, %zu): byte %zu is 0x%02x", c, n, i, (unsigned char) b.p[i]);
  hunt_buf_free (&b);

  /* memset16 */
  hunt_buf b16 = hunt_buf_new (count * sizeof (uint16_t), voff);
  memset (b16.p, HUNT_DEST_FILL, count * sizeof (uint16_t));
  r = k_memset16 ((uint16_t *) (void *) b16.p, v16, count);
  HEGEL_ASSERT (r == (void *) b16.p, "memset16 did not return its first argument");
  for (size_t i = 0; i < count; i++) {
    uint16_t got;
    memcpy (&got, b16.p + i * sizeof (got), sizeof (got));
    HEGEL_ASSERT (got == v16, "memset16 (s, 0x%x, %zu): value %zu is 0x%x",
                  (unsigned) v16, count, i, (unsigned) got);
  }
  hunt_buf_free (&b16);

  /* memset32 */
  hunt_buf b32 = hunt_buf_new (count * sizeof (uint32_t), voff);
  memset (b32.p, HUNT_DEST_FILL, count * sizeof (uint32_t));
  r = k_memset32 ((uint32_t *) (void *) b32.p, v32, count);
  HEGEL_ASSERT (r == (void *) b32.p, "memset32 did not return its first argument");
  for (size_t i = 0; i < count; i++) {
    uint32_t got;
    memcpy (&got, b32.p + i * sizeof (got), sizeof (got));
    HEGEL_ASSERT (got == v32, "memset32 (s, 0x%x, %zu): value %zu is 0x%x",
                  (unsigned) v32, count, i, (unsigned) got);
  }
  hunt_buf_free (&b32);

  /* memset64 */
  hunt_buf b64 = hunt_buf_new (count * sizeof (uint64_t), voff);
  memset (b64.p, HUNT_DEST_FILL, count * sizeof (uint64_t));
  r = k_memset64 ((uint64_t *) (void *) b64.p, v64, count);
  HEGEL_ASSERT (r == (void *) b64.p, "memset64 did not return its first argument");
  for (size_t i = 0; i < count; i++) {
    uint64_t got;
    memcpy (&got, b64.p + i * sizeof (got), sizeof (got));
    HEGEL_ASSERT (got == v64, "memset64 (s, 0x%llx, %zu): value %zu is 0x%llx",
                  (unsigned long long) v64, count, i, (unsigned long long) got);
  }
  hunt_buf_free (&b64);
}

int main (void)
{
  hegel_run_test_n (prop_memset_family, 2000);
  return 0;
}
