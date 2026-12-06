/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Shared by every test of lib/zlib_inflate/inflate.c:
**
**   1. the kernel code itself: inftrees.c, inffast.c and inflate.c are
**      #included from the checkout (never copied), so the tests reach the
**      static functions and the whole decoder is built with ASan + UBSan;
**   2. a deflate ENCODER written for the tests (zt_gen_*): it draws a list
**      of literals, matches and stored bytes, writes them as a stored, fixed
**      or dynamic block bit by bit, and keeps the bytes the stream must
**      decode to.  It shares no code and no table with the decoder: the
**      length/distance bases are derived from the rule in RFC 1951 3.2.5,
**      the Huffman codes from the algorithm in RFC 1951 3.2.2, and the
**      expected output from the definition of a match (copy one byte at a
**      time from `dist` bytes back);
**   3. a driver (zt_inflate_run) that feeds a stream to zlib_inflate() in
**      drawn input and output chunk sizes.  Every output chunk lives at the
**      end of a scratch buffer that is scribbled between calls, so a match
**      can only be resolved through the decoder's own window, and a write
**      past avail_out lands in an ASan redzone.
**
** Names: everything here is zt_ / ZT_.  The kernel files define short enum
** constants and macros (HEAD, TYPE, LEN, DIST, MATCH, COPY, BITS, BASE, code,
** min, max ...): test code must not use such names.
**
** Configuration compiled: CONFIG_ZLIB_DFLTCC off (s390 only), INFLATE_STRICT
** and PKZIP_BUG_WORKAROUND undefined (as in the kernel build), and
** CONFIG_HAVE_EFFICIENT_UNALIGNED_ACCESS on, as on x86-64, unless the test
** defines ZT_GENERIC_UNALIGNED before including this file (then inffast.c
** takes its get_unaligned16() path, the one other architectures run). */
#ifndef ZT_COMMON_H
#define ZT_COMMON_H

#include "hegel_c.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* The kernel build force-includes kconfig.h; inffast.c uses IS_ENABLED(). */
#include <linux/kconfig.h>
#ifndef ZT_GENERIC_UNALIGNED
#define CONFIG_HAVE_EFFICIENT_UNALIGNED_ACCESS 1
#endif

/* ZT_KERNEL_MEMCPY (test_nowindow_oneshot.c only): lib/decompress_inflate.c
** runs inflate with state->window == NULL and wsize == 0, and
** zlib_updatewindow() then calls memcpy (NULL, p, 0).  The kernel's memcpy
** has no nonnull attribute and copies nothing; glibc's is declared nonnull,
** which UBSan would report.  The wrapper skips only the zero-length call:
** any copy of one byte or more still goes to the real (ASan-checked)
** memcpy. */
#ifdef ZT_KERNEL_MEMCPY
static inline void *zt_kernel_memcpy (void *d, const void *s, size_t n)
{
  if (n != 0)
    memcpy (d, s, n);
  return d;
}
#define memcpy(d, s, n) zt_kernel_memcpy ((d), (s), (n))
#endif

#include "inftrees.c"
#include "inffast.c"
#include "inflate.c"

#ifdef ZT_KERNEL_MEMCPY
#undef memcpy
#endif

/* ------------------------------------------------------------------ */
/* Deflate constants, derived (RFC 1951 3.2.5), not copied             */
/* ------------------------------------------------------------------ */

static uint16_t zt_lbase[29], zt_dbase[30];
static uint8_t  zt_lext[29],  zt_dext[30];
static int      zt_tables_ready;

static void zt_tables_init (void)
{
  int i;

  if (zt_tables_ready)
    return;
  /* Length codes 257..285: eight codes without extra bits, then groups of
  ** four with 1, 2, 3, 4, 5 extra bits, then 285 = 258 with none. */
  for (i = 0; i < 29; i++)
    zt_lext[i] = (uint8_t) ((i < 8 || i == 28) ? 0 : (i - 4) / 4);
  zt_lbase[0] = 3;
  for (i = 1; i < 28; i++)
    zt_lbase[i] = (uint16_t) (zt_lbase[i - 1] + (1u << zt_lext[i - 1]));
  zt_lbase[28] = 258;
  /* Distance codes 0..29: four without extra bits, then pairs. */
  for (i = 0; i < 30; i++)
    zt_dext[i] = (uint8_t) (i < 4 ? 0 : (i - 2) / 2);
  zt_dbase[0] = 1;
  for (i = 1; i < 30; i++)
    zt_dbase[i] = (uint16_t) (zt_dbase[i - 1] + (1u << zt_dext[i - 1]));
  /* The format's fixed points: code 284 starts at 227, the last distance
  ** code covers 24577..32768. */
  if (zt_lbase[27] != 227 || zt_lext[27] != 5 || zt_dbase[29] != 24577 || zt_dext[29] != 13)
    hegel_health_fail ("zt_tables_init: length/distance tables are wrong (test bug)");
  zt_tables_ready = 1;
}

/* Index of the length code (0 = code 257) for a match length 3..258.
** `alt`: write 258 as code 284 + extra 31, which the format also allows. */
static int zt_len_index (unsigned len, int alt)
{
  int i;

  if (len == 258 && alt)
    return 27;
  for (i = 28; i > 0; i--)
    if (zt_lbase[i] <= len)
      break;
  return i;
}

static int zt_dist_index (unsigned dist)
{
  int i;

  for (i = 29; i > 0; i--)
    if (zt_dbase[i] <= dist)
      break;
  return i;
}

/* Adler-32 by its definition (RFC 1950 8.2), one modulo per byte. */
static uint32_t zt_adler32 (const uint8_t *p, size_t n)
{
  uint32_t a = 1, b = 0;
  size_t i;

  for (i = 0; i < n; i++) {
    a = (a + p[i]) % 65521u;
    b = (b + a) % 65521u;
  }
  return (b << 16) | a;
}

/* ------------------------------------------------------------------ */
/* Bit writer                                                          */
/* ------------------------------------------------------------------ */

typedef struct {
  uint8_t *buf;     /* zeroed, cap bytes */
  size_t   cap;
  size_t   nbits;
} zt_bw;

static void zt_bw_bit (zt_bw *w, unsigned bit)
{
  if ((w->nbits >> 3) >= w->cap) {
    hegel_health_fail ("zt_bw: the generator's stream buffer is too small (test bug)");
    return;
  }
  if (bit & 1u)
    w->buf[w->nbits >> 3] |= (uint8_t) (1u << (w->nbits & 7));
  w->nbits++;
}

/* The low `n` bits of `value`, least significant first (header fields,
** extra bits). */
static void zt_bw_bits (zt_bw *w, unsigned value, unsigned n)
{
  unsigned i;

  for (i = 0; i < n; i++)
    zt_bw_bit (w, (value >> i) & 1u);
}

/* A Huffman code word of `len` bits, most significant first. */
static void zt_bw_huff (zt_bw *w, unsigned word, unsigned len)
{
  unsigned i;

  if (len == 0) {
    hegel_health_fail ("zt_bw_huff: symbol without a code (test bug)");
    return;
  }
  for (i = len; i-- > 0;)
    zt_bw_bit (w, (word >> i) & 1u);
}

static void zt_bw_align (zt_bw *w)
{
  w->nbits = (w->nbits + 7) & ~(size_t) 7;
}

/* ------------------------------------------------------------------ */
/* Huffman codes (encoder side)                                        */
/* ------------------------------------------------------------------ */

typedef struct {
  uint8_t  len[288];
  uint16_t word[288];
} zt_huff;

/* RFC 1951 3.2.2: code words from code lengths. */
static void zt_huff_canon (zt_huff *h, int n)
{
  unsigned count[16] = { 0 }, next[16] = { 0 }, c = 0;
  int i, b;

  for (i = 0; i < n; i++)
    count[h->len[i]]++;
  count[0] = 0;
  for (b = 1; b <= 15; b++) {
    c = (c + count[b - 1]) << 1;
    next[b] = c;
  }
  for (i = 0; i < n; i++)
    h->word[i] = (uint16_t) (h->len[i] != 0 ? next[h->len[i]]++ : 0);
}

/* Give the m symbols used[0..m-1] the lengths of a complete prefix code no
** deeper than maxlen (m <= 2^maxlen): start from two leaves at depth 1 and
** split a leaf until there are m.  Which leaf is split is the shape:
** 0 the shallowest (balanced code), 1 the deepest (lengths 1, 2, 3 ... up
** to maxlen: codes longer than the decoder's root table), 2 a drawn one.
** A single symbol gets length 1: the one incomplete code deflate allows. */
static void zt_huff_lengths (hegel_testcase *tc, zt_huff *h, const int *used, int m, int maxlen)
{
  uint8_t depth[288];
  unsigned long kraft = 0;
  int n = 2, i, shape, rot;

  if (m <= 0)
    return;
  if (m == 1) {
    h->len[used[0]] = 1;
    return;
  }
  shape = hegel_draw_int (tc, 0, 2);
  depth[0] = depth[1] = 1;
  while (n < m) {
    int pick = -1;

    if (shape == 2) {
      int eligible = 0, want;

      for (i = 0; i < n; i++)
        if (depth[i] < maxlen)
          eligible++;
      want = eligible > 0 ? hegel_draw_int (tc, 0, eligible - 1) : 0;
      for (i = 0; i < n; i++)
        if (depth[i] < maxlen && want-- == 0) {
          pick = i;
          break;
        }
    } else {
      for (i = 0; i < n; i++) {
        if (depth[i] >= maxlen)
          continue;
        if (pick < 0 || (shape == 0 ? depth[i] < depth[pick] : depth[i] > depth[pick]))
          pick = i;
      }
    }
    if (pick < 0) {
      hegel_health_fail ("zt_huff_lengths: no leaf left to split (test bug)");
      return;
    }
    depth[pick]++;
    depth[n++] = depth[pick];
  }
  rot = hegel_draw_int (tc, 0, m - 1);
  for (i = 0; i < m; i++) {
    h->len[used[i]] = depth[(i + rot) % m];
    kraft += 1ul << (maxlen - depth[i]);
  }
  if (kraft != 1ul << maxlen)
    hegel_health_fail ("zt_huff_lengths: the generated code is not complete (test bug)");
}

/* ------------------------------------------------------------------ */
/* Stream generator                                                    */
/* ------------------------------------------------------------------ */

#define ZT_BLK_STORED   0
#define ZT_BLK_FIXED    1
#define ZT_BLK_DYNAMIC  2

#define ZT_MAX_SYMS     2048    /* literals + matches in one block */
#define ZT_MAX_BLOCKS   8

typedef struct {
  uint16_t len;     /* literal byte when dist == 0, else match length 3..258 */
  uint16_t dist;    /* 0, or match distance 1..32768 */
  uint8_t  alt;     /* length 258 written as code 284 + 31 */
} zt_sym;

typedef struct {
  int max_syms;     /* drawn literals / matches per coded block */
  int max_rep;      /* a drawn match is emitted up to this many times */
  int stored_max;   /* longest pattern-filled stored block (<= 65535) */
} zt_shape;

typedef struct {
  zt_bw    w;
  uint8_t *plain;       /* what the stream written so far decodes to */
  size_t   plain_len;
  size_t   plain_cap;
  unsigned max_dist;    /* matches reach at most this far back */
} zt_gen;

static void zt_gen_init (hegel_testcase *tc, zt_gen *g, size_t plain_cap, int max_blocks,
                         int enc_wbits)
{
  zt_tables_init ();
  memset (g, 0, sizeof (*g));
  g->plain_cap = plain_cap;
  g->plain = hegel_alloc (tc, plain_cap + 1);
  /* Worst case per block: a dynamic header is under 600 bytes, a match 48
  ** bits, a stored block 5 bytes plus its data (counted in plain_cap). */
  g->w.cap = 64 + plain_cap + (size_t) max_blocks * (1024 + 6 * ZT_MAX_SYMS);
  g->w.buf = hegel_alloc (tc, g->w.cap);
  g->max_dist = 1u << enc_wbits;
}

static void zt_emit_symbols (zt_bw *w, const zt_huff *ll, const zt_huff *dd,
                             const zt_sym *syms, int nsyms)
{
  int k;

  for (k = 0; k < nsyms; k++) {
    if (syms[k].dist == 0) {
      zt_bw_huff (w, ll->word[syms[k].len], ll->len[syms[k].len]);
    } else {
      int li = zt_len_index (syms[k].len, syms[k].alt);
      int di = zt_dist_index (syms[k].dist);

      zt_bw_huff (w, ll->word[257 + li], ll->len[257 + li]);
      zt_bw_bits (w, (unsigned) syms[k].len - zt_lbase[li], zt_lext[li]);
      zt_bw_huff (w, dd->word[di], dd->len[di]);
      zt_bw_bits (w, (unsigned) syms[k].dist - zt_dbase[di], zt_dext[di]);
    }
  }
  zt_bw_huff (w, ll->word[256], ll->len[256]);    /* end of block */
}

/* The fixed codes of RFC 1951 3.2.6. */
static void zt_fixed_codes (zt_huff *ll, zt_huff *dd)
{
  int i;

  memset (ll, 0, sizeof (*ll));
  memset (dd, 0, sizeof (*dd));
  for (i = 0; i < 288; i++)
    ll->len[i] = (uint8_t) (i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8);
  for (i = 0; i < 32; i++)
    dd->len[i] = 5;
  zt_huff_canon (ll, 288);
  zt_huff_canon (dd, 32);
}

/* A whole fixed-code block from an explicit symbol list (header included).
** The caller keeps the expected output itself. */
static void zt_emit_fixed_block (zt_bw *w, const zt_sym *syms, int nsyms, int bfinal)
{
  zt_huff ll, dd;

  zt_tables_init ();
  zt_fixed_codes (&ll, &dd);
  zt_bw_bits (w, bfinal ? 1u : 0u, 1);
  zt_bw_bits (w, ZT_BLK_FIXED, 2);
  zt_emit_symbols (w, &ll, &dd, syms, nsyms);
}

/* The two bytes of a zlib header (RFC 1950) announcing a 2^enc_wbits
** window, no preset dictionary, FCHECK correct. */
static void zt_emit_zlib_header (zt_bw *w, int enc_wbits, unsigned flevel)
{
  unsigned cmf = ((unsigned) (enc_wbits - 8) << 4) | 8u;
  unsigned flg = (flevel & 3u) << 6;
  unsigned rem = (cmf * 256u + flg) % 31u;

  if (rem != 0)
    flg += 31u - rem;
  zt_bw_bits (w, cmf, 8);
  zt_bw_bits (w, flg, 8);
}

/* The header of a dynamic block (RFC 1951 3.2.7) for the two codes: counts,
** the code-length code, then the nlen + ndist lengths, run-length coded
** when `rle` is drawn (symbols 16, 17, 18 with drawn run lengths). */
static void zt_emit_dynamic_header (hegel_testcase *tc, zt_bw *w, const zt_huff *ll, int nlen,
                                    const zt_huff *dd, int ndist)
{
  static const uint8_t zt_order[19] =
    { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
  uint8_t seq[320], cls[320], clx[320];
  bool    in_cl[19] = { false };
  int     used[19];
  int     nseq = 0, ncl = 0, m = 0, need = 4, ncode, i;
  bool    rle = hegel_draw_bool (tc);
  zt_huff clh;

  memset (&clh, 0, sizeof (clh));
  for (i = 0; i < nlen; i++)
    seq[nseq++] = ll->len[i];
  for (i = 0; i < ndist; i++)
    seq[nseq++] = dd->len[i];

  i = 0;
  while (i < nseq) {
    int run = 1, take = 1;

    while (i + run < nseq && seq[i + run] == seq[i])
      run++;
    if (rle && seq[i] == 0 && run >= 3) {
      take = hegel_draw_int (tc, 3, run < 138 ? run : 138);
      cls[ncl] = (uint8_t) (take >= 11 ? 18 : 17);
      clx[ncl] = (uint8_t) (take >= 11 ? take - 11 : take - 3);
    } else if (rle && i > 0 && seq[i] == seq[i - 1] && run >= 3) {
      take = hegel_draw_int (tc, 3, run < 6 ? run : 6);
      cls[ncl] = 16;
      clx[ncl] = (uint8_t) (take - 3);
    } else {
      cls[ncl] = seq[i];
      clx[ncl] = 0;
    }
    in_cl[cls[ncl]] = true;
    ncl++;
    i += take;
  }

  for (i = 0; i < 19; i++)
    if (in_cl[i])
      used[m++] = i;
  if (m == 1) {
    /* The code-length code must be complete: give it a second symbol. */
    used[1] = (used[0] + 1) % 19;
    m = 2;
  }
  zt_huff_lengths (tc, &clh, used, m, 7);
  zt_huff_canon (&clh, 19);
  for (i = 0; i < 19; i++)
    if (clh.len[zt_order[i]] != 0 && i + 1 > need)
      need = i + 1;
  ncode = hegel_draw_int (tc, need, 19);

  zt_bw_bits (w, (unsigned) (nlen - 257), 5);
  zt_bw_bits (w, (unsigned) (ndist - 1), 5);
  zt_bw_bits (w, (unsigned) (ncode - 4), 4);
  for (i = 0; i < ncode; i++)
    zt_bw_bits (w, clh.len[zt_order[i]], 3);
  for (i = 0; i < ncl; i++) {
    zt_bw_huff (w, clh.word[cls[i]], clh.len[cls[i]]);
    if (cls[i] == 16)
      zt_bw_bits (w, clx[i], 2);
    else if (cls[i] == 17)
      zt_bw_bits (w, clx[i], 3);
    else if (cls[i] == 18)
      zt_bw_bits (w, clx[i], 7);
  }
}

/* A stored block's body: LEN, NLEN, the bytes.  The 3 header bits are
** already written. */
static void zt_gen_stored (hegel_testcase *tc, zt_gen *g, const zt_shape *sh)
{
  size_t   room = g->plain_cap - g->plain_len, n, i, pos;
  uint8_t *dst = g->plain + g->plain_len;

  if (hegel_draw_bool (tc)) {
    unsigned seed = (unsigned) hegel_draw_int (tc, 0, 255);
    unsigned step = (unsigned) hegel_draw_int (tc, 0, 3);

    n = (size_t) hegel_draw_int (tc, 0, sh->stored_max);
    if (n > room)
      n = room;
    for (i = 0; i < n; i++)
      dst[i] = (uint8_t) (seed + i * step);
  } else {
    uint8_t tmp[48];
    int     got = hegel_draw_bytes (tc, 0, 48, tmp, 48);

    n = (size_t) got;
    if (n > room)
      n = room;
    for (i = 0; i < n; i++)
      dst[i] = tmp[i];
  }
  zt_bw_align (&g->w);
  zt_bw_bits (&g->w, (unsigned) n & 0xffffu, 16);
  zt_bw_bits (&g->w, ~(unsigned) n & 0xffffu, 16);
  pos = g->w.nbits >> 3;
  if (pos + n > g->w.cap) {
    hegel_health_fail ("zt_gen_stored: the generator's stream buffer is too small (test bug)");
    return;
  }
  for (i = 0; i < n; i++)
    g->w.buf[pos + i] = dst[i];
  g->w.nbits += 8 * n;
  g->plain_len += n;
}

/* A fixed or dynamic block's body: drawn literals and matches, the codes,
** the symbols, end of block. */
static void zt_gen_coded (hegel_testcase *tc, zt_gen *g, const zt_shape *sh, int dynamic)
{
  static const uint16_t edge_len[] =
    { 3, 4, 10, 11, 12, 18, 19, 34, 35, 66, 67, 130, 131, 226, 227, 257, 258 };
  const int n_edge = (int) (sizeof (edge_len) / sizeof (edge_len[0]));
  zt_sym  *syms = hegel_alloc (tc, ZT_MAX_SYMS * sizeof (zt_sym));
  zt_huff *ll = hegel_alloc (tc, sizeof (zt_huff));
  zt_huff *dd = hegel_alloc (tc, sizeof (zt_huff));
  int      nsyms = 0, want = hegel_draw_int (tc, 0, sh->max_syms), k, i;

  for (k = 0; k < want && nsyms < ZT_MAX_SYMS; k++) {
    unsigned len, dist, maxd, rep = 1, r, alt = 0;

    if (g->plain_len == 0 || !hegel_draw_bool (tc)) {
      /* a literal */
      if (g->plain_len >= g->plain_cap)
        break;
      len = (unsigned) hegel_draw_int (tc, 0, 255);
      g->plain[g->plain_len++] = (uint8_t) len;
      syms[nsyms].len = (uint16_t) len;
      syms[nsyms].dist = 0;
      syms[nsyms].alt = 0;
      nsyms++;
      continue;
    }
    /* a match: length, then a distance that stays inside the history */
    if (hegel_draw_bool (tc))
      len = edge_len[hegel_draw_int (tc, 0, n_edge - 1)];
    else
      len = (unsigned) hegel_draw_int (tc, 3, 258);
    maxd = g->plain_len < g->max_dist ? (unsigned) g->plain_len : g->max_dist;
    switch (hegel_draw_int (tc, 0, 2)) {
    case 0:     /* short: overlapping copies, the 1- and 2-byte patterns */
      dist = (unsigned) hegel_draw_int (tc, 1, maxd < 8 ? (int) maxd : 8);
      break;
    case 1:
      dist = (unsigned) hegel_draw_int (tc, 1, (int) maxd);
      break;
    default:    /* as far back as the history / the window allows */
      dist = maxd - (unsigned) hegel_draw_int (tc, 0, maxd > 2 ? 2 : (int) maxd - 1);
      break;
    }
    if (len == 258)
      alt = hegel_draw_bool (tc) ? 1 : 0;
    if (sh->max_rep > 1 && hegel_draw_bool (tc))
      rep = (unsigned) hegel_draw_int (tc, 2, sh->max_rep);
    for (r = 0; r < rep && nsyms < ZT_MAX_SYMS && g->plain_len + len <= g->plain_cap; r++) {
      unsigned j;

      /* the definition of a match: one byte at a time, source may overlap */
      for (j = 0; j < len; j++) {
        g->plain[g->plain_len] = g->plain[g->plain_len - dist];
        g->plain_len++;
      }
      syms[nsyms].len = (uint16_t) len;
      syms[nsyms].dist = (uint16_t) dist;
      syms[nsyms].alt = (uint8_t) alt;
      nsyms++;
    }
  }

  if (!dynamic) {
    zt_fixed_codes (ll, dd);
  } else {
    bool in_ll[288] = { false }, in_d[30] = { false };
    int  used[288];
    int  m, last, nlen, ndist;

    in_ll[256] = true;
    for (k = 0; k < nsyms; k++) {
      if (syms[k].dist == 0) {
        in_ll[syms[k].len] = true;
      } else {
        in_ll[257 + zt_len_index (syms[k].len, syms[k].alt)] = true;
        in_d[zt_dist_index (syms[k].dist)] = true;
      }
    }
    /* symbols that have a code but never occur */
    for (k = hegel_draw_int (tc, 0, 6); k > 0; k--)
      in_ll[hegel_draw_int (tc, 0, 285)] = true;
    for (k = hegel_draw_int (tc, 0, 3); k > 0; k--)
      in_d[hegel_draw_int (tc, 0, 29)] = true;

    m = 0;
    last = 256;
    for (i = 0; i < 286; i++)
      if (in_ll[i]) {
        used[m++] = i;
        last = i;
      }
    zt_huff_lengths (tc, ll, used, m, 15);
    nlen = hegel_draw_int (tc, last + 1, 286);     /* last >= 256, so nlen >= 257 */

    m = 0;
    last = 0;
    for (i = 0; i < 30; i++)
      if (in_d[i]) {
        used[m++] = i;
        last = i;
      }
    zt_huff_lengths (tc, dd, used, m, 15);
    ndist = hegel_draw_int (tc, last + 1, 30);

    zt_huff_canon (ll, 286);
    zt_huff_canon (dd, 30);
    zt_emit_dynamic_header (tc, &g->w, ll, nlen, dd, ndist);
  }
  zt_emit_symbols (&g->w, ll, dd, syms, nsyms);
}

/* One deflate block of a drawn type, appended to g. */
static void zt_gen_block (hegel_testcase *tc, zt_gen *g, const zt_shape *sh, int bfinal)
{
  int type = hegel_draw_int (tc, ZT_BLK_STORED, ZT_BLK_DYNAMIC);

  zt_bw_bits (&g->w, bfinal ? 1u : 0u, 1);
  zt_bw_bits (&g->w, (unsigned) type, 2);
  if (type == ZT_BLK_STORED)
    zt_gen_stored (tc, g, sh);
  else
    zt_gen_coded (tc, g, sh, type == ZT_BLK_DYNAMIC);
}

typedef struct {
  uint8_t *comp;        /* the stream (case memory, zt_gen's buffer) */
  size_t   comp_len;
  uint8_t *plain;       /* what it decodes to */
  size_t   plain_len;
  int      wrap;        /* zlib header and Adler-32 trailer around it */
  int      enc_wbits;   /* no match reaches further back than 2^enc_wbits */
  int      nblocks;
  size_t   blk_end_bit[ZT_MAX_BLOCKS];  /* bits from the stream's first byte */
  size_t   blk_end_out[ZT_MAX_BLOCKS];  /* output bytes when block i ends */
} zt_stream;

/* A complete, valid stream: 1..max_blocks blocks, the last one final. */
static void zt_gen_stream (hegel_testcase *tc, zt_stream *s, int wrap, int enc_wbits,
                           int max_blocks, const zt_shape *sh, size_t plain_cap)
{
  zt_gen g;
  int    b;

  memset (s, 0, sizeof (*s));
  if (max_blocks > ZT_MAX_BLOCKS)
    max_blocks = ZT_MAX_BLOCKS;
  zt_gen_init (tc, &g, plain_cap, max_blocks, enc_wbits);
  s->wrap = wrap;
  s->enc_wbits = enc_wbits;
  if (wrap)
    zt_emit_zlib_header (&g.w, enc_wbits, (unsigned) hegel_draw_int (tc, 0, 3));
  s->nblocks = hegel_draw_int (tc, 1, max_blocks);
  for (b = 0; b < s->nblocks; b++) {
    zt_gen_block (tc, &g, sh, b == s->nblocks - 1);
    s->blk_end_bit[b] = g.w.nbits;
    s->blk_end_out[b] = g.plain_len;
  }
  zt_bw_align (&g.w);
  if (wrap) {
    uint32_t a = zt_adler32 (g.plain, g.plain_len);

    zt_bw_bits (&g.w, a >> 24, 8);
    zt_bw_bits (&g.w, a >> 16, 8);
    zt_bw_bits (&g.w, a >> 8, 8);
    zt_bw_bits (&g.w, a, 8);
  }
  s->comp = g.w.buf;
  s->comp_len = g.w.nbits >> 3;
  s->plain = g.plain;
  s->plain_len = g.plain_len;
}

static void zt_note_stream (hegel_testcase *tc, const zt_stream *s, int window_bits)
{
  char msg[160];

  snprintf (msg, sizeof (msg),
            "stream: %s, %d block(s), %zu bytes -> %zu bytes, distances <= 2^%d, windowBits %d",
            s->wrap ? "zlib" : "raw", s->nblocks, s->comp_len, s->plain_len, s->enc_wbits,
            window_bits);
  hegel_note (tc, msg);
}

/* ------------------------------------------------------------------ */
/* Buffers and the inflate stream                                      */
/* ------------------------------------------------------------------ */

/* malloc of exactly n bytes (1 when n == 0), so ASan sees a one-byte
** overrun; NULL is a broken test machine, not a finding. */
static uint8_t *zt_malloc (size_t n)
{
  uint8_t *p = malloc (n != 0 ? n : 1);

  if (p == NULL)
    hegel_health_fail ("zt_malloc: out of memory");
  return p;
}

static uint8_t *zt_exact_copy (const uint8_t *src, size_t n)
{
  uint8_t *p = zt_malloc (n);
  size_t   i;

  for (i = 0; i < n; i++)
    p[i] = src[i];
  return p;
}

typedef struct {
  z_stream strm;
  void    *ws;
} zt_inflater;

/* A stream as a kernel caller sets it up: a workspace of
** zlib_inflate_workspacesize() bytes (vmalloc / kmalloc in the kernel, not
** zeroed: here filled with `fill`), then zlib_inflateInit2(). */
static void zt_inflater_init (zt_inflater *z, int window_bits, int fill)
{
  size_t n = (size_t) zlib_inflate_workspacesize ();
  int    rc;

  memset (&z->strm, 0, sizeof (z->strm));
  z->ws = zt_malloc (n);
  memset (z->ws, fill, n);
  z->strm.workspace = z->ws;
  rc = zlib_inflateInit2 (&z->strm, window_bits);
  HEGEL_ASSERT (rc == Z_OK, "zlib_inflateInit2 (windowBits %d) returned %d", window_bits, rc);
}

static void zt_inflater_free (zt_inflater *z)
{
  int rc = zlib_inflateEnd (&z->strm);

  HEGEL_ASSERT (rc == Z_OK, "zlib_inflateEnd returned %d", rc);
  free (z->ws);
  z->ws = NULL;
}

/* ------------------------------------------------------------------ */
/* Chunked driver                                                      */
/* ------------------------------------------------------------------ */

#define ZT_STARVED  100   /* input used up, output space left, stream not over */
#define ZT_CAPPED   101   /* acc_cap bytes produced and the stream wants more */
#define ZT_STUCK    102   /* the call budget ran out (never expected) */

#define ZT_OUT_CHUNK_MAX  600   /* above 258: inflate_fast() can run in a chunk */
#define ZT_DRAWN_CHUNKS   48    /* per-call sizes drawn before falling back */

typedef struct {
  int in_mode;    /* 0 all input at once, 1 chunks of in_k, 2 a drawn size per refill */
  int in_k;
  int out_mode;   /* 0 all the space at once, 1 chunks of out_k, 2 a drawn size per call */
  int out_k;
} zt_chunking;

static zt_chunking zt_draw_chunking (hegel_testcase *tc)
{
  zt_chunking ck;

  ck.in_mode = hegel_draw_int (tc, 0, 2);
  ck.in_k = ck.in_mode == 1 ? hegel_draw_int (tc, 1, 64) : 0;
  ck.out_mode = hegel_draw_int (tc, 0, 2);
  ck.out_k = ck.out_mode == 1 ? hegel_draw_int (tc, 1, ZT_OUT_CHUNK_MAX) : 0;
  return ck;
}

typedef struct {
  int    ret;       /* zlib's last return value, or ZT_STARVED / ZT_CAPPED / ZT_STUCK */
  size_t out_len;   /* bytes produced, now in acc[] */
  size_t in_used;   /* bytes of in[] consumed */
  int    calls;
} zt_run;

/* Feed in[0..in_len) to zlib_inflate (strm, flush) until it reports the end
** of the stream or an error, or cannot go on.  Output is collected in
** acc[0..acc_cap).
**
** Each call gets a fresh output chunk at the END of a scratch buffer:
** a write past avail_out hits the redzone, and since the bytes written are
** moved to acc[] and scribbled over after every call, earlier output is
** never next to next_out: a match that reaches back before this call's
** output can only be served from the decoder's window.
**
** Also checked here, on every call (zlib.h, "inflate"): avail_out never
** grows, next_out advances by exactly the bytes written, and Z_BUF_ERROR
** ("no progress is possible") never comes back while both input and output
** space were offered. */
static zt_run zt_inflate_run (hegel_testcase *tc, z_stream *strm, const uint8_t *in, size_t in_len,
                              uint8_t *acc, size_t acc_cap, zt_chunking ck, int flush)
{
  zt_run   r = { 0, 0, 0, 0 };
  size_t   in_pos = 0;
  size_t   scratch_cap = ck.out_mode == 0 ? acc_cap : ZT_OUT_CHUNK_MAX;
  uint8_t *scratch = zt_malloc (scratch_cap);
  size_t   budget = 2 * (in_len + acc_cap) + 8 * ZT_DRAWN_CHUNKS + 64;
  int      in_draws = 0, out_draws = 0;

  memset (scratch, 0xEE, scratch_cap != 0 ? scratch_cap : 1);
  strm->next_in = in;
  strm->avail_in = 0;
  for (;;) {
    size_t   room = acc_cap - r.out_len, oc, n;
    uint8_t *chunk;
    int      ret;

    if (strm->avail_in == 0 && in_pos < in_len) {
      size_t ic = in_len - in_pos;

      if (ck.in_mode == 1) {
        if (ic > (size_t) ck.in_k)
          ic = (size_t) ck.in_k;
      } else if (ck.in_mode == 2) {
        size_t want = 7;

        if (in_draws < ZT_DRAWN_CHUNKS) {
          in_draws++;
          want = (size_t) hegel_draw_int (tc, 0, 40);
        }
        if (ic > want)
          ic = want;
      }
      strm->next_in = in + in_pos;
      strm->avail_in = ic;
      in_pos += ic;
    }

    oc = room;
    if (ck.out_mode == 1) {
      if (oc > (size_t) ck.out_k)
        oc = (size_t) ck.out_k;
    } else if (ck.out_mode == 2) {
      size_t want = 300;

      if (out_draws < ZT_DRAWN_CHUNKS) {
        out_draws++;
        want = (size_t) hegel_draw_int (tc, 0, ZT_OUT_CHUNK_MAX);
      }
      if (oc > want)
        oc = want;
    }
    chunk = scratch + (scratch_cap - oc);
    strm->next_out = chunk;
    strm->avail_out = oc;

    ret = zlib_inflate (strm, flush);
    r.calls++;
    r.ret = ret;

    HEGEL_ASSERT (strm->avail_out <= oc, "avail_out grew from %zu to %lu", oc, strm->avail_out);
    n = oc - (size_t) strm->avail_out;
    HEGEL_ASSERT (strm->next_out == chunk + n,
                  "next_out moved by %td bytes while avail_out dropped by %zu",
                  strm->next_out - chunk, n);
    if (n != 0) {
      memcpy (acc + r.out_len, chunk, n);
      memset (chunk, 0xEE, n);
      r.out_len += n;
    }

    if (ret != Z_OK && ret != Z_BUF_ERROR)
      break;
    if (ret == Z_BUF_ERROR) {
      if (strm->avail_in != 0) {
        if (room == 0) {
          r.ret = ZT_CAPPED;
          break;
        }
        HEGEL_ASSERT (oc == 0,
                      "Z_BUF_ERROR with %lu bytes of input and %zu bytes of output space offered",
                      strm->avail_in, oc);
      } else if (in_pos == in_len) {
        if (room == 0) {
          r.ret = ZT_CAPPED;
          break;
        }
        if (oc != 0) {
          r.ret = ZT_STARVED;
          break;
        }
      }
    }
    if ((size_t) r.calls > budget) {
      r.ret = ZT_STUCK;
      break;
    }
  }
  r.in_used = in_pos - (size_t) strm->avail_in;
  free (scratch);
  return r;
}

#endif /* ZT_COMMON_H */
