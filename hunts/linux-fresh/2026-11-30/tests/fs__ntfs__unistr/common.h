/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Shared by every test of fs/ntfs/unistr.c (Linux v7.4-rc2).
**
** What a test gets by including this file, in this order:
**
**   1. libc, hegel_c.h, and the tools/include headers the kernel code needs;
**   2. <linux/nls.h>: the kernel's own header (see shim/linux/nls.h), after
**      which the name wchar_t means the kernel's 16-bit type;
**   3. a counting allocator behind kmalloc / kvmalloc / kmem_cache_alloc and
**      their free functions: exact-size blocks (ASan sees a one-byte overrun),
**      garbage-filled unless zeroing was asked for, each remembered with the
**      interface it came from, with one allocation that can be made to fail;
**   4. fs/nls/nls_base.c, compiled as is: utf8s_to_utf16s(), utf16s_to_utf8s()
**      (the two functions the nls=utf8 paths of unistr.c call) and the
**      built-in `default_table` (ISO 8859-1, what load_nls_default() falls
**      back to), which the tests use as the volume's NLS table;
**   5. fs/ntfs/unistr.c, compiled as is, with fs/ntfs/ntfs.h replaced by
**      shim/ntfs_shim.h (its include guard is defined before the #include);
**   6. generators and small independent models (a UTF-8 / UTF-16 encoder and
**      a strict UTF-8 decoder written from the encoding's definition, a
**      two-phase name collation).
**
** Configuration: 64-bit little-endian, CONFIG_NLS_DEFAULT="iso8859-1" (the
** Kconfig default; only load_nls_default() reads it and no test calls it),
** DEBUG off (ntfs_debug() compiles to nothing, as in a production build).
*/
#ifndef HUNT_NTFS_UNISTR_COMMON_H
#define HUNT_NTFS_UNISTR_COMMON_H

#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hegel_c.h"

#include <linux/types.h>
#include <linux/compiler.h>
#include <linux/kernel.h>
#include <linux/string.h>
#include <linux/spinlock.h>
#include <linux/module.h>       /* shim */
#include <linux/kmod.h>         /* shim */
#include <asm/byteorder.h>      /* shim */
#include <linux/nls.h>          /* shim -> include/linux/nls.h; renames wchar_t */

#include "shim/ntfs_shim.h"

/* Kernel allocations are tracked below and every test checks the count of
** live blocks itself, so LeakSanitizer adds nothing here; switched off so
** that an end-of-process leak report cannot turn a green run red. */
const char *__asan_default_options (void);
const char *__asan_default_options (void)
{
  return "detect_leaks=0";
}

/* ------------------------------------------------------------------------
** The allocator behind the kernel's allocation calls
** ------------------------------------------------------------------------ */

enum {
  HUNT_KMALLOC  = 1,
  HUNT_KVMALLOC = 2,
  HUNT_CACHE    = 4,
};

struct hunt_block {
  void  *p;
  size_t size;
  int    kind;
};

#define HUNT_MAX_LIVE 32

static struct hunt_block hunt_live[HUNT_MAX_LIVE];
static int  hunt_nlive;            /* blocks allocated and not yet freed */
static long hunt_alloc_calls;      /* allocation attempts since the last reset */
static long hunt_fail_at = -1;     /* attempt (0-based) that returns NULL; -1: none */

/* Start counting allocation attempts from zero; attempt number `fail_at`
** fails (-1: none does). */
static void hunt_alloc_reset (long fail_at)
{
  hunt_alloc_calls = 0;
  hunt_fail_at = fail_at;
}

static void *hunt_alloc_block (size_t size, int kind, bool zeroed)
{
  void *p;

  if (hunt_alloc_calls++ == hunt_fail_at)
    return NULL;
  if (size > ((size_t) 1 << 30)) {
    hegel_fail ("the kernel code asked for an allocation above 1 GiB");
    return NULL;
  }
  if (hunt_nlive == HUNT_MAX_LIVE) {
    hegel_health_fail ("hunt allocator: live-block table full");
    return NULL;
  }
  p = malloc (size);
  if (!p) {
    hegel_health_fail ("hunt allocator: host malloc failed");
    return NULL;
  }
  /* Not zeroed unless asked for: 0xA5 makes a missing terminator visible. */
  memset (p, zeroed ? 0 : 0xA5, size);
  hunt_live[hunt_nlive].p = p;
  hunt_live[hunt_nlive].size = size;
  hunt_live[hunt_nlive].kind = kind;
  hunt_nlive++;
  return p;
}

static void hunt_free_block (const void *p, int kinds_ok)
{
  int i;

  if (!p)
    return;
  for (i = 0; i < hunt_nlive; i++)
    if (hunt_live[i].p == p)
      break;
  if (i == hunt_nlive) {
    hegel_fail ("free of a pointer the kernel allocator did not return "
                "(a double free, or a buffer the caller owns)");
    return;
  }
  if (!(hunt_live[i].kind & kinds_ok)) {
    hegel_fail ("block released through the wrong interface "
                "(kmalloc / kvmalloc / kmem_cache mismatch)");
    return;
  }
  free (hunt_live[i].p);
  hunt_live[i] = hunt_live[hunt_nlive - 1];
  hunt_nlive--;
}

/* ntfs_name_cache: created in fs/ntfs/super.c:3071 with object size
** (NTFS_MAX_NAME_LEN+2) * sizeof(__le16), no constructor.  Objects are
** handed out at exactly that size and not zeroed. */
#define HUNT_NAME_CACHE_OBJ_SIZE ((NTFS_MAX_NAME_LEN + 2) * sizeof (__le16))

static char hunt_name_cache_tag;
static struct kmem_cache *ntfs_name_cache = (struct kmem_cache *) &hunt_name_cache_tag;

static void *hunt_cache_alloc (struct kmem_cache *cache)
{
  if (cache != ntfs_name_cache) {
    hegel_fail ("kmem_cache_alloc from a cache other than ntfs_name_cache");
    return NULL;
  }
  return hunt_alloc_block (HUNT_NAME_CACHE_OBJ_SIZE, HUNT_CACHE, false);
}

static void hunt_cache_free (struct kmem_cache *cache, const void *p)
{
  if (cache != ntfs_name_cache) {
    hegel_fail ("kmem_cache_free to a cache other than ntfs_name_cache");
    return;
  }
  hunt_free_block (p, HUNT_CACHE);
}

#undef GFP_NOFS
#undef __GFP_ZERO
#define GFP_NOFS    0x1u
#define __GFP_ZERO  0x2u

#define kmalloc(size, flags) \
  hunt_alloc_block ((size_t) (size), HUNT_KMALLOC, ((flags) & __GFP_ZERO) != 0)
#define kvmalloc(size, flags) \
  hunt_alloc_block ((size_t) (size), HUNT_KVMALLOC, ((flags) & __GFP_ZERO) != 0)
#define kmem_cache_alloc(cache, flags)  hunt_cache_alloc (cache)
#define kfree(p)                        hunt_free_block ((p), HUNT_KMALLOC)
#define kvfree(p)                       hunt_free_block ((p), HUNT_KMALLOC | HUNT_KVMALLOC)
#define kmem_cache_free(cache, p)       hunt_cache_free ((cache), (p))

/* fs/ntfs/debug.h: messages only. */
#define ntfs_debug(fmt, ...)        do { } while (0)
#define ntfs_error(sb, fmt, ...)    do { } while (0)
#define ntfs_warning(sb, fmt, ...)  do { } while (0)

/* ------------------------------------------------------------------------
** The kernel code under test
** ------------------------------------------------------------------------ */

#define CONFIG_NLS_DEFAULT "iso8859-1"
#include <fs/nls/nls_base.c>

#define _LINUX_NTFS_H           /* keep the real fs/ntfs/ntfs.h out */
#include <fs/ntfs/unistr.c>

/* Two volumes, as fs/ntfs/super.c sets them up: nls=utf8 (nls_utf8 true,
** the table itself is not consulted on that path), and the built-in default
** table of nls_base.c (ISO 8859-1; the code point of byte b is b, and
** neither direction converts 0). */
static const struct ntfs_volume hunt_vol_utf8 = {
  .sb = NULL,
  .nls_map = &default_table,
  .nls_utf8 = true,
};

static const struct ntfs_volume hunt_vol_latin1 = {
  .sb = NULL,
  .nls_map = &default_table,
  .nls_utf8 = false,
};

/* ------------------------------------------------------------------------
** Test-side helpers
** ------------------------------------------------------------------------ */

#define HUNT_COUNT(a) ((int) (sizeof (a) / sizeof ((a)[0])))

/* A heap block of exactly `nbytes` bytes holding a copy of src, for buffers
** the kernel code reads: one byte past the end is an ASan report.  Free it
** with free() on the green path. */
static void *hunt_exact_copy (const void *src, size_t nbytes)
{
  void *p = malloc (nbytes);

  if (!p) {
    hegel_health_fail ("host malloc failed");
    return NULL;
  }
  if (nbytes)
    memcpy (p, src, nbytes);
  return p;
}

/* Release what ntfs_nlstoucs() returned, the way its callers do: names
** bounded by NTFS_MAX_NAME_LEN come from ntfs_name_cache (namei.c:218),
** larger bounds from kvmalloc (super.c:609, kvfree). */
static void hunt_free_uname (__le16 *uname, int max_name_len)
{
  if (max_name_len > NTFS_MAX_NAME_LEN)
    kvfree (uname);
  else
    kmem_cache_free (ntfs_name_cache, uname);
}

/* The bounds ntfs_nlstoucs() is called with in the tree, and small ones
** (the parameter is documented as "maximum number of Unicode characters
** allowed", and any bound up to 255 runs the same code as 255). */
static int hunt_draw_max_name_len (hegel_testcase *tc)
{
  switch (hegel_draw_int (tc, 0, 4)) {
  case 0:
    return NTFS_MAX_NAME_LEN;           /* namei.c:207, named_stream.c:1426 */
  case 1:
    return 256;                         /* FSLABEL_MAX, super.c:594 */
  case 2:
    return 4096;                        /* PATH_MAX, reparse.c:925 */
  default:
    return hegel_draw_int (tc, 0, 24);
  }
}

/* ---- Unicode scalar values and their encodings (the models) ---- */

/* A Unicode scalar value other than 0: any code point in 1..0x10FFFF that
** is not a surrogate.  Drawn by encoded length, with the edges of each
** length class on purpose. */
static uint32_t hunt_draw_scalar (hegel_testcase *tc)
{
  static const uint32_t edge[] = {
    0x01, 0x7f, 0x80, 0x7ff, 0x800, 0xd7ff, 0xe000, 0xfffd, 0xffff,
    0x10000, 0x10ffff,
  };
  uint32_t v;

  switch (hegel_draw_int (tc, 0, 4)) {
  case 0:
    return (uint32_t) hegel_draw_int (tc, 0x01, 0x7f);
  case 1:
    return (uint32_t) hegel_draw_int (tc, 0x80, 0x7ff);
  case 2:
    /* 0x800..0xffff without the 0x800 surrogates */
    v = (uint32_t) hegel_draw_int (tc, 0x800, 0xffff - 0x800);
    return v >= 0xd800 ? v + 0x800 : v;
  case 3:
    return (uint32_t) hegel_draw_int (tc, 0x10000, 0x10ffff);
  default:
    return edge[hegel_draw_int (tc, 0, HUNT_COUNT (edge) - 1)];
  }
}

/* UTF-8 of one scalar value; returns the number of bytes (1..4). */
static int hunt_utf8_encode (uint32_t cp, uint8_t *out)
{
  if (cp < 0x80) {
    out[0] = (uint8_t) cp;
    return 1;
  }
  if (cp < 0x800) {
    out[0] = (uint8_t) (0xC0 | (cp >> 6));
    out[1] = (uint8_t) (0x80 | (cp & 0x3F));
    return 2;
  }
  if (cp < 0x10000) {
    out[0] = (uint8_t) (0xE0 | (cp >> 12));
    out[1] = (uint8_t) (0x80 | ((cp >> 6) & 0x3F));
    out[2] = (uint8_t) (0x80 | (cp & 0x3F));
    return 3;
  }
  out[0] = (uint8_t) (0xF0 | (cp >> 18));
  out[1] = (uint8_t) (0x80 | ((cp >> 12) & 0x3F));
  out[2] = (uint8_t) (0x80 | ((cp >> 6) & 0x3F));
  out[3] = (uint8_t) (0x80 | (cp & 0x3F));
  return 4;
}

/* UTF-16 of one scalar value; returns the number of code units (1 or 2). */
static int hunt_utf16_encode (uint32_t cp, uint16_t *out)
{
  if (cp < 0x10000) {
    out[0] = (uint16_t) cp;
    return 1;
  }
  cp -= 0x10000;
  out[0] = (uint16_t) (0xD800 + (cp >> 10));
  out[1] = (uint16_t) (0xDC00 + (cp & 0x3FF));
  return 2;
}

/* Strict UTF-8: decode one scalar value from s[0..len), len >= 1.  Returns
** the bytes used (1..4), or -1 for anything ill-formed: a stray continuation
** byte, a truncated sequence, an overlong form, a surrogate, a value above
** 0x10FFFF, a 5- or 6-byte form, 0xFE / 0xFF. */
static int hunt_utf8_decode (const uint8_t *s, int len, uint32_t *cp)
{
  uint8_t  b0 = s[0];
  int      more, i;
  uint32_t v, lowest;

  if (b0 < 0x80) {
    *cp = b0;
    return 1;
  }
  if (b0 >= 0xC0 && b0 <= 0xDF) {
    more = 1; v = b0 & 0x1F; lowest = 0x80;
  } else if (b0 >= 0xE0 && b0 <= 0xEF) {
    more = 2; v = b0 & 0x0F; lowest = 0x800;
  } else if (b0 >= 0xF0 && b0 <= 0xF7) {
    more = 3; v = b0 & 0x07; lowest = 0x10000;
  } else {
    return -1;
  }
  if (len < more + 1)
    return -1;
  for (i = 1; i <= more; i++) {
    if ((s[i] & 0xC0) != 0x80)
      return -1;
    v = (v << 6) | (s[i] & 0x3F);
  }
  if (v < lowest || v > 0x10FFFF || (v >= 0xD800 && v <= 0xDFFF))
    return -1;
  *cp = v;
  return more + 1;
}

/* A text drawn as scalar values and held in both encodings.
** `utf8` and `utf16` are case memory (hegel_alloc); copy with
** hunt_exact_copy before handing either to the kernel code. */
struct hunt_text {
  uint8_t  *utf8;
  int       n8;         /* bytes */
  uint16_t *utf16;
  int       n16;        /* UTF-16 code units */
};

/* Draw a text of about `want16` UTF-16 units from few choices: a pattern of
** 1..4 scalar values repeated, then a tail of 0..3 more.  The pattern is
** repeated as often as fits under want16 (so with one-unit scalars the
** total is exactly want16, and a two-unit scalar can straddle it). */
static struct hunt_text hunt_draw_text_units (hegel_testcase *tc, int want16)
{
  uint32_t pat[4], tail[3];
  int      npat, ntail, i, r, reps, pat16 = 0, tail16 = 0;
  uint16_t tmp16[2];
  struct hunt_text t;

  npat = hegel_draw_int (tc, 1, 4);
  for (i = 0; i < npat; i++) {
    pat[i] = hunt_draw_scalar (tc);
    pat16 += hunt_utf16_encode (pat[i], tmp16);
  }
  ntail = hegel_draw_int (tc, 0, 3);
  for (i = 0; i < ntail; i++) {
    tail[i] = hunt_draw_scalar (tc);
    tail16 += hunt_utf16_encode (tail[i], tmp16);
  }
  reps = want16 > tail16 ? (want16 - tail16) / pat16 : 0;

  /* at most 4 bytes and 2 units per scalar value */
  t.utf8 = hegel_alloc (tc, (size_t) (reps * npat + ntail) * 4 + 1);
  t.utf16 = hegel_alloc (tc, ((size_t) (reps * npat + ntail) * 2 + 1) * sizeof (uint16_t));
  t.n8 = 0;
  t.n16 = 0;
  for (r = 0; r < reps; r++)
    for (i = 0; i < npat; i++) {
      t.n8 += hunt_utf8_encode (pat[i], t.utf8 + t.n8);
      t.n16 += hunt_utf16_encode (pat[i], t.utf16 + t.n16);
    }
  for (i = 0; i < ntail; i++) {
    t.n8 += hunt_utf8_encode (tail[i], t.utf8 + t.n8);
    t.n16 += hunt_utf16_encode (tail[i], t.utf16 + t.n16);
  }
  return t;
}

/* ---- Names for the comparison functions, and their model ---- */

/* The five characters ntfs_collate_names() documents as invalid. */
static bool hunt_is_invalid_char (uint16_t c)
{
  return c == '"' || c == '*' || c == '<' || c == '>' || c == '?';
}

/* One UTF-16 unit for a name that will be compared: from a small pool (so
** two names share prefixes and collide after case folding), around the end
** of the upcase table (`uplen`, the bound the kernel code checks), or any
** value.  `lowest` is 0 or 1: whether U+0000 may appear. */
static uint16_t hunt_draw_cmp_char (hegel_testcase *tc, uint32_t uplen, int lowest)
{
  static const uint16_t pool[] = {
    'a', 'b', 'A', 'B', '!', '"', '*', '<', '>', '?', '@', 'z',
    0x01, 0x7fff, 0x8000, 0xffff,
  };
  int v;

  switch (hegel_draw_int (tc, 0, 4)) {
  case 0:
  case 1:
    return pool[hegel_draw_int (tc, 0, HUNT_COUNT (pool) - 1)];
  case 4:
    /* U+0000 on purpose, where the caller allows it */
    return lowest == 0 ? 0 : 'a';
  case 2:
    /* uplen - 1, uplen, uplen + 1 */
    v = (int) uplen + hegel_draw_int (tc, -1, 1);
    if (v < lowest)
      v = lowest;
    if (v > 0xffff)
      v = 0xffff;
    return (uint16_t) v;
  default:
    return (uint16_t) hegel_draw_int (tc, lowest, 0xffff);
  }
}

/* An upcase table of `uplen` entries, as $UpCase could hold on disk: mostly
** identity, some entries folded onto another character.  Kept sane in the
** two ways the comparison contracts need: U+0000 folds to itself and
** nothing else folds to it, and the five invalid characters fold to
** themselves and nothing else folds to one of them. */
static uint16_t *hunt_draw_upcase (hegel_testcase *tc, uint32_t uplen)
{
  uint16_t *up = hegel_alloc (tc, ((size_t) uplen + 1) * sizeof (uint16_t));
  uint32_t  c;

  for (c = 0; c < uplen; c++)
    up[c] = (uint16_t) c;
  if (uplen > 1) {
    int nfold = hegel_draw_int (tc, 0, 6), i;

    for (i = 0; i < nfold; i++) {
      uint32_t from = (uint32_t) hegel_draw_int (tc, 1, (int) uplen - 1);
      uint16_t to = hunt_draw_cmp_char (tc, uplen, 1);

      if (!hunt_is_invalid_char ((uint16_t) from) && !hunt_is_invalid_char (to))
        up[from] = to;
    }
  }
  return up;
}

static uint16_t hunt_fold (uint16_t c, bool ic, const uint16_t *up, uint32_t uplen)
{
  return (ic && c < uplen) ? up[c] : c;
}

/* What ntfs_collate_names() documents, in two phases instead of one loop:
** find the first position where the (folded) names differ, order by the
** characters there or else by length; then, if asked, -EINVAL when one of
** the name1 characters looked at on the way is invalid. */
static int hunt_model_collate (const uint16_t *a, uint32_t la,
                               const uint16_t *b, uint32_t lb,
                               bool check_invalid, bool ic,
                               const uint16_t *up, uint32_t uplen)
{
  uint32_t common = la < lb ? la : lb;
  uint32_t p = 0, looked_at, i;
  int      order;

  while (p < common && hunt_fold (a[p], ic, up, uplen) == hunt_fold (b[p], ic, up, uplen))
    p++;
  if (p < common)
    order = hunt_fold (a[p], ic, up, uplen) < hunt_fold (b[p], ic, up, uplen) ? -1 : 1;
  else
    order = la < lb ? -1 : (la > lb ? 1 : 0);

  looked_at = p < la ? p + 1 : la;
  if (check_invalid)
    for (i = 0; i < looked_at; i++)
      if (hunt_is_invalid_char (a[i]))
        return -EINVAL;
  return order;
}

static int hunt_sign (int x)
{
  return x < 0 ? -1 : (x > 0 ? 1 : 0);
}

/* The size of the upcase table: small (so name characters fall on both
** sides of its end), now and then the full 64k of a real $UpCase. */
static uint32_t hunt_draw_uplen (hegel_testcase *tc)
{
  uint32_t uplen = (uint32_t) hegel_draw_int (tc, 0, 0x80);

  if (hegel_draw_int (tc, 0, 15) == 15)
    uplen = 0x10000;
  return uplen;
}

/* Another character that folds to the same thing as c, if there is one
** among the first 256 table entries (else c itself). */
static uint16_t hunt_case_variant (hegel_testcase *tc, uint16_t c,
                                   const uint16_t *up, uint32_t uplen)
{
  uint32_t span = uplen < 0x100 ? uplen : 0x100;
  uint32_t start, k;
  uint16_t folded = hunt_fold (c, true, up, uplen);

  if (span == 0)
    return c;
  start = (uint32_t) hegel_draw_int (tc, 0, (int) span - 1);
  for (k = 0; k < span; k++) {
    uint32_t cand = start + k < span ? start + k : start + k - span;

    if (cand != c && up[cand] == folded)
      return (uint16_t) cand;
  }
  return c;
}

/* Two names that are related: equal, equal up to case, different in one
** place, or one a prefix of the other, far more often than two independent
** names would be.  Case memory; `lowest` as for hunt_draw_cmp_char. */
struct hunt_pair {
  uint16_t *a;
  uint32_t  la;
  uint16_t *b;
  uint32_t  lb;
};

static struct hunt_pair hunt_draw_name_pair (hegel_testcase *tc, const uint16_t *up,
                                             uint32_t uplen, int lowest, int max_len)
{
  struct hunt_pair p;
  uint32_t i, keep, extra;
  int      mode;

  p.la = (uint32_t) hegel_draw_int (tc, 0, max_len);
  p.a = hegel_alloc (tc, ((size_t) p.la + 1) * sizeof (uint16_t));
  for (i = 0; i < p.la; i++)
    p.a[i] = hunt_draw_cmp_char (tc, uplen, lowest);

  mode = hegel_draw_int (tc, 0, 2);
  if (mode == 2) {                      /* a shared prefix, then anything */
    keep = (uint32_t) hegel_draw_int (tc, 0, (int) p.la);
    extra = (uint32_t) hegel_draw_int (tc, 0, max_len - (int) keep);
  } else {                              /* the same length */
    keep = p.la;
    extra = 0;
  }
  p.lb = keep + extra;
  p.b = hegel_alloc (tc, ((size_t) p.lb + 1) * sizeof (uint16_t));
  for (i = 0; i < keep; i++)
    p.b[i] = hegel_draw_bool (tc) ? hunt_case_variant (tc, p.a[i], up, uplen) : p.a[i];
  for (i = keep; i < p.lb; i++)
    p.b[i] = hunt_draw_cmp_char (tc, uplen, lowest);
  if (mode == 1 && p.lb > 0) {          /* the same length, one place redrawn */
    int at = hegel_draw_int (tc, 0, (int) p.lb - 1);

    p.b[at] = hunt_draw_cmp_char (tc, uplen, lowest);
  }
  return p;
}

/* Attach a name to the counterexample report (first 16 units, hex). */
static void hunt_note_units (hegel_testcase *tc, const char *label,
                             const uint16_t *u, uint32_t len)
{
  char     buf[256];
  int      off = snprintf (buf, sizeof buf, "%s: %u units:", label, (unsigned) len);
  uint32_t i;

  for (i = 0; i < len && i < 16; i++)
    off += snprintf (buf + off, sizeof buf - (size_t) off, " %04x", (unsigned) u[i]);
  hegel_note (tc, buf);
}

#endif /* HUNT_NTFS_UNISTR_COMMON_H */
