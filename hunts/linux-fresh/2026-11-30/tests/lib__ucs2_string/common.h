/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Shared by every test of lib/ucs2_string.c: the kernel file itself (built
** into the test, so ASan and UBSan instrument it), exact-size buffers, a
** generator for UCS-2 code units and a UTF-8 decoder to check the encoder
** against.
*/
#ifndef UCS2_STRING_COMMON_H
#define UCS2_STRING_COMMON_H

#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#include "hegel_c.h"

/* lib/ucs2_string.c from the checkout (the Makefile passes its path).  It
** includes <linux/ucs2_string.h> (shim/, forwarding to the kernel's header,
** which brings ucs2_char_t and the inline ucs2_as_utf8) and
** <linux/module.h> (shim/). */
#ifndef KERNEL_UCS2_STRING_C
#error "KERNEL_UCS2_STRING_C is not defined: build through this directory's Makefile"
#endif
#include KERNEL_UCS2_STRING_C

/* ---- Exact-size buffers ----
**
** guard_malloc (size) returns `size` bytes whose last byte is the last byte
** of a malloc block, so ASan reports the first byte read or written past
** `size`.  The block starts GUARD_PAD bytes earlier: with size 0 the pointer
** is still a real one-past-the-end pointer into a live block (a bare
** malloc (0) would get one addressable byte from ASan).  Filled with 0xa5:
** a terminator the code under test forgot to write is not there by luck, and
** unwritten 16-bit units read as 0xa5a5, never as NUL.
**
** Allocate these after the last draw and free them before returning: a draw
** may end the test case from inside the engine, and a plain malloc block
** would be left behind. */
#define GUARD_PAD 16

static inline void *guard_malloc (size_t size)
{
  unsigned char *base = malloc (GUARD_PAD + size);

  if (base == NULL)
    hegel_health_fail ("guard_malloc: out of memory");
  memset (base, 0xa5, GUARD_PAD + size);
  return base + GUARD_PAD;
}

static inline void *guard_dup (const void *from, size_t size)
{
  void *p = guard_malloc (size);

  if (size > 0)
    memcpy (p, from, size);
  return p;
}

static inline void guard_free (void *p)
{
  free ((unsigned char *) p - GUARD_PAD);
}

/* ---- Generators ---- */

/* One UCS-2 code unit, never 0.  A quarter of the draws land on a value
** where the UTF-8 length changes (0x7f/0x80, 0x7ff/0x800), on the surrogate
** range (plain characters in UCS-2) or at the top of the range. */
static inline ucs2_char_t gen_char (hegel_testcase *tc)
{
  static const ucs2_char_t edges[] = {
    0x0001, 0x007f, 0x0080, 0x00ff, 0x0100, 0x07ff, 0x0800, 0x0fff, 0x1000,
    0xd7ff, 0xd800, 0xdbff, 0xdc00, 0xdfff, 0xe000, 0xfffe, 0xffff
  };
  const int n_edges = (int) (sizeof edges / sizeof edges[0]);

  switch (hegel_draw_int (tc, 0, 3)) {
  case 0:
    return (ucs2_char_t) hegel_draw_int (tc, 0x0001, 0x007f);
  case 1:
    return (ucs2_char_t) hegel_draw_int (tc, 0x0080, 0x07ff);
  case 2:
    return (ucs2_char_t) hegel_draw_int (tc, 0x0800, 0xffff);
  default:
    return edges[hegel_draw_int (tc, 0, n_edges - 1)];
  }
}

/* n non-NUL code units followed by a NUL, in case-owned memory (n + 1
** units).  Copy the part a test wants into a guard_malloc buffer. */
static inline ucs2_char_t *gen_chars (hegel_testcase *tc, size_t n)
{
  ucs2_char_t *s = hegel_alloc (tc, (n + 1) * sizeof *s);

  for (size_t i = 0; i < n; i++)
    s[i] = gen_char (tc);
  s[n] = 0;
  return s;
}

/* ---- UTF-8, from its definition ---- */

/* Bytes a code unit takes in UTF-8 (RFC 3629, section 3: up to U+007F one
** byte, up to U+07FF two, up to U+FFFF three). */
static inline size_t utf8_len (ucs2_char_t c)
{
  return c < 0x80 ? 1 : c < 0x800 ? 2 : 3;
}

/* Decode one character from p[0..avail).  Returns the bytes it took (1..3)
** and stores the code unit, or returns 0 when p does not start with one
** whole, well-formed, shortest-form sequence of at most three bytes.
**
** A decoder written from the RFC 3629 table; the kernel code under test is
** the encoder, so neither is the other retyped.  One deliberate difference
** from the RFC: U+D800..U+DFFF are accepted, because a UCS-2 string has no
** surrogate pairs and ucs2_as_utf8_l encodes each unit on its own. */
static inline size_t utf8_decode_one (const u8 *p, size_t avail, ucs2_char_t *out)
{
  if (avail >= 1 && p[0] < 0x80) {
    *out = p[0];
    return 1;
  }
  if (avail >= 2 && (p[0] & 0xe0) == 0xc0 && (p[1] & 0xc0) == 0x80) {
    unsigned v = ((unsigned) (p[0] & 0x1f) << 6) | (unsigned) (p[1] & 0x3f);

    if (v < 0x80)
      return 0;                 /* overlong */
    *out = (ucs2_char_t) v;
    return 2;
  }
  if (avail >= 3 && (p[0] & 0xf0) == 0xe0 && (p[1] & 0xc0) == 0x80 && (p[2] & 0xc0) == 0x80) {
    unsigned v = ((unsigned) (p[0] & 0x0f) << 12) | ((unsigned) (p[1] & 0x3f) << 6)
                 | (unsigned) (p[2] & 0x3f);

    if (v < 0x800)
      return 0;                 /* overlong */
    *out = (ucs2_char_t) v;
    return 3;
  }
  return 0;
}

/* Decode the whole of p[0..len) into out[0..cap).  Returns the number of
** code units, or -1 when the bytes are not a run of whole characters or
** hold more than cap of them. */
static inline long utf8_decode_all (const u8 *p, size_t len, ucs2_char_t *out, size_t cap)
{
  size_t pos = 0;
  size_t k = 0;

  while (pos < len) {
    ucs2_char_t c = 0;
    size_t used = utf8_decode_one (p + pos, len - pos, &c);

    if (used == 0 || k == cap)
      return -1;
    out[k++] = c;
    pos += used;
  }
  return (long) k;
}

/* What ucs2_as_utf8_l (dest, src, limit, maxlength) == r promises about
** dest[0..maxlength), for a source src[0..limit) without NUL (lib/ucs2_string.c,
** the comment above ucs2_as_utf8_l):
**   - "using no more than @maxlength bytes": r <= maxlength;
**   - "whole utf8 characters ... from the ucs2 string": dest[0..r) decodes to
**     src[0..k) for some k <= limit, nothing cut in the middle;
**   - it copies as many as fit: k == limit, or src[k] needs more bytes than
**     the maxlength - r left;
**   - "No NUL character will be appended if the output length equals
**     @maxlength", so one is when it does not: r < maxlength => dest[r] == 0.
** `src` here is the test's own copy of the source. */
static inline void check_utf8_output (hegel_testcase *tc, const u8 *dest, unsigned long r,
                                      unsigned long maxlength, const ucs2_char_t *src,
                                      size_t limit)
{
  ucs2_char_t *back = hegel_alloc (tc, (limit + 1) * sizeof *back);
  long k;

  HEGEL_ASSERT_LE (r, maxlength, "more bytes reported than the buffer holds");

  k = utf8_decode_all (dest, r, back, limit);
  HEGEL_ASSERT (k >= 0,
                "dest[0..%lu) is not a run of at most %zu whole UTF-8 characters", r, limit);
  HEGEL_ASSERT_BYTES_EQ (back, src, (size_t) k * sizeof *back,
                         "the %ld characters in dest are not the first %ld of src", k, k);

  if ((size_t) k < limit)
    HEGEL_ASSERT_GT (utf8_len (src[k]), maxlength - r,
                     "src[%ld]=0x%04x left out although it fits: %lu of %lu bytes used",
                     k, (unsigned) src[k], r, maxlength);

  if (r < maxlength)
    HEGEL_ASSERT_EQ (dest[r], 0, "no NUL at dest[%lu] although maxlength is %lu", r, maxlength);
}

#endif /* UCS2_STRING_COMMON_H */
