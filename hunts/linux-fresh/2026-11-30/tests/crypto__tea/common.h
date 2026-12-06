/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Shared by the crypto/tea.c tests (Linux v7.4-rc2):
**
**   - the kernel file itself, included below so it is compiled with the
**     test's sanitizers and its static functions are reachable;
**   - the module's load / unload, with crypto_register_algs standing in for
**     the crypto core: the tests reach the ciphers only through the
**     struct crypto_alg entries the module registers, by cra_name, the way
**     crypto/cipher.c does (cia_setkey / cia_encrypt / cia_decrypt);
**   - a transform allocated like crypto/api.c:415 does (zeroed, exactly
**     sizeof (tfm) + cra_ctxsize bytes) and exact-size heap buffers, so ASan
**     sees any access past what the algorithm declared;
**   - generators for keys and blocks;
**   - an independent model of TEA, XTEA and XETA (see below).
**
** Everything here is prefixed tt_ ; tea.c owns tea_*, xtea_*, xeta_*, TEA_*
** and XTEA_*.
**
** Configuration: 64-bit little-endian userspace build, cra_alignmask 0 (what
** tea.c declares), no CONFIG_* variants in the file.
*/
#ifndef TEA_TEST_COMMON_H
#define TEA_TEST_COMMON_H

/* System headers and hegel-c first: the kernel headers that follow define
** short macros (min, max, likely, noinline, ...) that must not be in force
** while libc headers are read. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hegel_c.h"

/* crypto/tea.c, straight from the kernel checkout (the Makefile passes its
** path as a string literal). */
#include TEA_KERNEL_C

#define TT_BLOCK 8     /* bytes in a block of all three ciphers */
#define TT_KEY   16    /* bytes in a key of all three ciphers */
#define TT_NALGS 3

enum { TT_TEA, TT_XTEA, TT_XETA };

/* The names users ask the crypto API for (MODULE_ALIAS_CRYPTO at
** tea.c:254-256; crypto/testmgr.c:4753-4774 tests ecb(tea), ecb(xeta),
** ecb(xtea)). */
static const char *const tt_names[TT_NALGS] = { "tea", "xtea", "xeta" };

/* ---- Module load / unload ---- */

static struct crypto_alg *tt_reg_algs;    /* what tea_mod_init registered */
static int                tt_reg_count;
static int                tt_unreg_ok;

/* Stand-in for the crypto core's registration (crypto/algapi.c:531): record
** the array.  Declared in shim/crypto/algapi.h. */
int crypto_register_algs (struct crypto_alg *algs, int count)
{
  tt_reg_algs  = algs;
  tt_reg_count = count;
  return 0;
}

void crypto_unregister_algs (struct crypto_alg *algs, int count)
{
  tt_unreg_ok = (algs == tt_reg_algs && count == tt_reg_count);
}

/* main() calls this before the run: the module's init, as do_initcalls
** would call it.  A test binary that cannot load the module has nothing to
** test: exit 2. */
static void tt_module_init (void)
{
  int rc = hegel_shim_initcall ();
  if (rc != 0 || tt_reg_algs == NULL || tt_reg_count <= 0) {
    fprintf (stderr, "crypto/tea.c: module init returned %d and registered %d algorithms\n",
             rc, tt_reg_count);
    exit (2);
  }
}

/* main() returns this after a green run: the module's exit must hand back
** exactly what its init registered (tea.c:246 and :251 name the same array
** and count). */
static int tt_module_exit (void)
{
  hegel_shim_exitcall ();
  if (!tt_unreg_ok) {
    fprintf (stderr, "crypto/tea.c: module exit did not unregister what init registered\n");
    return 1;
  }
  return 0;
}

/* The registered algorithm called tt_names[which], or NULL. */
static struct crypto_alg *tt_alg (int which)
{
  for (int i = 0; i < tt_reg_count; i++)
    if (strcmp (tt_reg_algs[i].cra_name, tt_names[which]) == 0)
      return &tt_reg_algs[i];
  return NULL;
}

/* The same, with the shape every test here is built on checked first.  If
** tea.c stops being three 8-byte-block ciphers that accept 16-byte keys at
** any buffer alignment, the tests need rewriting: a health failure, not a
** finding.  Call it inside a test case. */
static struct crypto_alg *tt_alg_checked (int which)
{
  struct crypto_alg *alg = tt_alg (which);

  if (alg == NULL) {
    hegel_health_fail ("crypto/tea.c does not register tea, xtea and xeta any more");
    return NULL;
  }
  if ((alg->cra_flags & CRYPTO_ALG_TYPE_MASK) != CRYPTO_ALG_TYPE_CIPHER
      || alg->cra_blocksize != TT_BLOCK
      || alg->cra_alignmask != 0
      || alg->cra_u.cipher.cia_min_keysize > TT_KEY
      || alg->cra_u.cipher.cia_max_keysize < TT_KEY
      || alg->cra_u.cipher.cia_setkey == NULL
      || alg->cra_u.cipher.cia_encrypt == NULL
      || alg->cra_u.cipher.cia_decrypt == NULL)
    hegel_health_fail ("crypto/tea.c: an algorithm is no longer a single-block cipher with "
                       "8-byte blocks, 16-byte keys and alignmask 0; these tests assume that");
  return alg;
}

/* ---- Transforms and buffers ---- */

/* A transform as __crypto_alloc_tfm makes one for a cipher with alignmask 0
** (crypto/api.c:415-420): kzalloc (sizeof (*tfm) + cra_ctxsize), then
** __crt_alg.  calloc of exactly that size: an access past the declared
** context is an ASan report. */
static struct crypto_tfm *tt_tfm_new (struct crypto_alg *alg)
{
  struct crypto_tfm *tfm = calloc (1, sizeof (struct crypto_tfm) + alg->cra_ctxsize);

  if (tfm == NULL) {
    hegel_health_fail ("out of memory");
    return NULL;
  }
  tfm->__crt_alg = alg;
  return tfm;
}

static void tt_tfm_free (struct crypto_tfm *tfm)
{
  free (tfm);
}

/* The three calls of crypto/cipher.c for an alignmask-0 cipher: straight
** through the registered function pointers (cipher.c:54 and :75).  The key
** length is always TT_KEY: crypto_cipher_setkey (cipher.c:48) lets nothing
** else through when min == max == 16. */
static int tt_setkey (struct crypto_tfm *tfm, const uint8_t *key)
{
  return tfm->__crt_alg->cra_u.cipher.cia_setkey (tfm, key, TT_KEY);
}

static void tt_encrypt (struct crypto_tfm *tfm, uint8_t *dst, const uint8_t *src)
{
  tfm->__crt_alg->cra_u.cipher.cia_encrypt (tfm, dst, src);
}

static void tt_decrypt (struct crypto_tfm *tfm, uint8_t *dst, const uint8_t *src)
{
  tfm->__crt_alg->cra_u.cipher.cia_decrypt (tfm, dst, src);
}

static void tt_crypt (struct crypto_tfm *tfm, bool enc, uint8_t *dst, const uint8_t *src)
{
  if (enc)
    tt_encrypt (tfm, dst, src);
  else
    tt_decrypt (tfm, dst, src);
}

/* A heap block of exactly lead + n bytes whose LAST n bytes are the data
** (a copy of src, or 0x5A filler when src is NULL).  The data ends where the
** block ends, so ASan sees a read or write of one byte too many; lead != 0
** gives a data pointer that is not 8-byte aligned.  Release with
** tt_exact_free (p, lead). */
static uint8_t *tt_exact (const uint8_t *src, size_t n, size_t lead)
{
  uint8_t *base = malloc (lead + n);

  if (base == NULL) {
    hegel_health_fail ("out of memory");
    return NULL;
  }
  memset (base, 0xA5, lead);
  if (src != NULL)
    memcpy (base + lead, src, n);
  else
    memset (base + lead, 0x5A, n);
  return base + lead;
}

static void tt_exact_free (uint8_t *p, size_t lead)
{
  free (p - lead);
}

/* ---- Generators ---- */

/* One 32-bit word.  Half the time a value at an edge of what the ciphers do
** with a word (add with carry out of bit 31, << 4, >> 5, the sum's own
** constant and its negation), otherwise any word. */
static uint32_t tt_draw_word (hegel_testcase *tc)
{
  static const uint32_t edges[] = {
    0x00000000u, 0x00000001u, 0x7fffffffu, 0x80000000u, 0x80000001u,
    0xfffffffeu, 0xffffffffu, 0x07ffffffu, 0xf8000000u, 0x0000001fu,
    0x9e3779b9u, 0x61c88647u
  };
  int n_edges = (int) (sizeof edges / sizeof edges[0]);

  if (hegel_draw_bool (tc))
    return edges[hegel_draw_int (tc, 0, n_edges - 1)];
  return (uint32_t) hegel_draw_u64 (tc, 0, UINT32_MAX);
}

/* n_words drawn words, stored one after the other, low byte first.  Any
** bytes are a valid key or block; storing words this way only makes the
** edge values land on the words tea.c computes with. */
static void tt_draw_words (hegel_testcase *tc, uint8_t *buf, int n_words)
{
  for (int i = 0; i < n_words; i++) {
    uint32_t w = tt_draw_word (tc);
    buf[4 * i + 0] = (uint8_t) (w & 0xff);
    buf[4 * i + 1] = (uint8_t) ((w >> 8) & 0xff);
    buf[4 * i + 2] = (uint8_t) ((w >> 16) & 0xff);
    buf[4 * i + 3] = (uint8_t) ((w >> 24) & 0xff);
  }
}

static void tt_draw_key (hegel_testcase *tc, uint8_t key[TT_KEY])
{
  tt_draw_words (tc, key, TT_KEY / 4);
}

static void tt_draw_block (hegel_testcase *tc, uint8_t block[TT_BLOCK])
{
  tt_draw_words (tc, block, TT_BLOCK / 4);
}

/* "what = aa bb cc ..." as a note, for the counterexample report (n <= 16). */
static void tt_note_hex (hegel_testcase *tc, const char *what, const uint8_t *p, size_t n)
{
  char   line[128];
  size_t at = (size_t) snprintf (line, sizeof line, "%.40s =", what);

  for (size_t i = 0; i < n && at + 4 < sizeof line; i++)
    at += (size_t) snprintf (line + at, sizeof line - at, " %02x", (unsigned) p[i]);
  hegel_note (tc, line);
}

/* ---- The model ----
**
** TEA, XTEA and XETA written from their published descriptions, in a shape
** that shares nothing with tea.c's loops:
**
**   - a cycle counter c = 0 .. 31 drives the loop, and the running sum is
**     recomputed as a multiple of delta for each cycle; tea.c keeps a
**     running sum and, for XTEA and XETA, stops when it reaches a sentinel
**     (tea.c:133, :153);
**   - decryption undoes cycles 31 .. 0 through the same mixing function
**     instead of a second hand-written loop;
**   - arithmetic is done in 64 bits and reduced mod 2^32 by hand;
**   - words are read and written one byte at a time, low byte first.
**
** One cycle updates v0 from v1, then v1 from the new v0.
**
**   TEA  (Wheeler & Needham 1994): sum = (c+1) * delta for both halves;
**        v0 += ((v1 << 4) + k0) ^ (v1 + sum) ^ ((v1 >> 5) + k1)
**        v1 += ((v0 << 4) + k2) ^ (v0 + sum) ^ ((v0 >> 5) + k3)
**   XTEA (Needham & Wheeler 1997, "Tea extensions"): the first half uses
**        sum = c * delta and key word k[sum & 3], the second half
**        sum = (c+1) * delta and k[(sum >> 11) & 3];
**        v += (((w << 4) ^ (w >> 5)) + w) ^ (sum + k[..])
**   XETA: the 1997 note prints that update as
**        (w << 4 ^ w >> 5) + w ^ sum + k[..], which C reads as XTEA above;
**        XETA is the same line read with ^ binding tighter than +
**        (tea.c:10-12, "XTEA in the wrong order"; crypto/Kconfig:563-564):
**        v += ((w << 4) ^ (w >> 5)) + (w ^ sum) + k[..]
**        Nothing but tea.c itself pins XETA down further.
**
** Keys are four words and blocks two, each stored low byte first: the layout
** of the kernel's own test vectors and, for the all-zero vector, of the
** published ones (see test_tea_model.c).
*/
#define TT_M32(x)       ((uint64_t) (x) & UINT64_C (0xffffffff))
#define TT_MODEL_DELTA  UINT64_C (0x9e3779b9)   /* 2^32 / golden ratio, as published */
#define TT_MODEL_CYCLES 32

static uint64_t tt_model_load (const uint8_t *p)
{
  return (uint64_t) p[0] | ((uint64_t) p[1] << 8) | ((uint64_t) p[2] << 16)
         | ((uint64_t) p[3] << 24);
}

static void tt_model_store (uint8_t *p, uint64_t v)
{
  p[0] = (uint8_t) (v & 0xff);
  p[1] = (uint8_t) ((v >> 8) & 0xff);
  p[2] = (uint8_t) ((v >> 16) & 0xff);
  p[3] = (uint8_t) ((v >> 24) & 0xff);
}

/* What one half of a cycle adds to a word: w is the other word, sum the
** multiple of delta in force, k the four key words.  All below 2^32. */
static uint64_t tt_model_mix (int which, bool first_half, uint64_t w, uint64_t sum,
                              const uint64_t k[4])
{
  uint64_t shl = TT_M32 (w << 4);
  uint64_t shr = w >> 5;

  if (which == TT_TEA) {
    uint64_t ka = first_half ? k[0] : k[2];
    uint64_t kb = first_half ? k[1] : k[3];
    return TT_M32 (shl + ka) ^ TT_M32 (w + sum) ^ TT_M32 (shr + kb);
  } else {
    uint64_t kw = first_half ? k[sum & 3] : k[(sum >> 11) & 3];
    if (which == TT_XTEA)
      return TT_M32 ((shl ^ shr) + w) ^ TT_M32 (sum + kw);
    return TT_M32 ((shl ^ shr) + (w ^ sum) + kw);
  }
}

/* out = E_key (in) when enc, D_key (in) otherwise.  key: TT_KEY bytes; in
** and out: TT_BLOCK bytes, which may be the same buffer. */
static void tt_model_crypt (int which, bool enc, const uint8_t *key, const uint8_t *in,
                            uint8_t *out)
{
  uint64_t k[4];
  uint64_t v0 = tt_model_load (in);
  uint64_t v1 = tt_model_load (in + 4);

  for (int i = 0; i < 4; i++)
    k[i] = tt_model_load (key + 4 * i);

  for (int step = 0; step < TT_MODEL_CYCLES; step++) {
    uint64_t c          = (uint64_t) (enc ? step : TT_MODEL_CYCLES - 1 - step);
    uint64_t sum_before = TT_M32 (c * TT_MODEL_DELTA);
    uint64_t sum_after  = TT_M32 ((c + 1) * TT_MODEL_DELTA);
    uint64_t s_first    = which == TT_TEA ? sum_after : sum_before;
    uint64_t s_second   = sum_after;

    if (enc) {
      v0 = TT_M32 (v0 + tt_model_mix (which, true, v1, s_first, k));
      v1 = TT_M32 (v1 + tt_model_mix (which, false, v0, s_second, k));
    } else {
      /* a - b mod 2^32 as a + 2^32 - b, with a, b < 2^32 */
      v1 = TT_M32 (v1 + (UINT64_C (1) << 32) - tt_model_mix (which, false, v0, s_second, k));
      v0 = TT_M32 (v0 + (UINT64_C (1) << 32) - tt_model_mix (which, true, v1, s_first, k));
    }
  }

  tt_model_store (out, v0);
  tt_model_store (out + 4, v1);
}

#endif /* TEA_TEST_COMMON_H */
