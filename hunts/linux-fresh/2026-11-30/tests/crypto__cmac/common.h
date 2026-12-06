/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Shared by every test of crypto/cmac.c: the kernel file itself (compiled
** into the test's translation unit, statics and all), the child ciphers the
** harness stands in for, a driver that calls the template's shash callbacks
** the way crypto/shash.c does for a BLOCK_ONLY | FINAL_NONZERO algorithm,
** and a model CMAC written from NIST SP 800-38B.
**
** Nothing here is kernel text.  The kernel source is reached through
** KERNEL_CMAC_C, a string the Makefile defines. */

#ifndef CMAC_COMMON_H
#define CMAC_COMMON_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hegel_c.h"

#include <cmac_kapi.h>          /* shim/: the crypto core stand-in */

#include KERNEL_CMAC_C          /* $(KERNEL)/crypto/cmac.c */

/* ---- child ciphers -------------------------------------------------- */

static inline uint64_t h_mix64 (uint64_t z)
{
  z ^= z >> 30;
  z *= 0xbf58476d1ce4e5b9ULL;
  z ^= z >> 27;
  z *= 0x94d049bb133111ebULL;
  z ^= z >> 31;
  return z;
}

static inline uint64_t h_load64 (const u8 *p)
{
  uint64_t v;

  memcpy (&v, p, sizeof v);
  return v;
}

static inline void h_store64 (u8 *p, uint64_t v)
{
  memcpy (p, &v, sizeof v);
}

/* "toy": a keyed, nonlinear function of the whole block, for 8- and 16-byte
** blocks, any key length.  Not a cipher anyone should use; CMAC only ever
** encrypts, so all a differential test needs is that every key byte and
** every input byte changes the output, and that it is not linear (a linear
** cipher would hide swapped or dropped blocks). */
static int toy_setkey (struct crypto_cipher *c, const u8 *key, unsigned int keylen)
{
  uint64_t     k0 = 0x9e3779b97f4a7c15ULL;
  uint64_t     k1 = 0xc2b2ae3d27d4eb4fULL;
  unsigned int i;

  for (i = 0; i < keylen; i++) {
    k0 = h_mix64 (k0 ^ key[i]);
    k1 = h_mix64 (k1 + k0 + i);
  }
  k1 = h_mix64 (k1 ^ keylen);
  h_store64 (c->ks, k0);
  h_store64 (c->ks + 8, k1);
  c->ks_n = 16;
  return 0;
}

static void toy_encrypt (struct crypto_cipher *c, u8 *dst, const u8 *src)
{
  uint64_t k0 = h_load64 (c->ks);
  uint64_t k1 = h_load64 (c->ks + 8);

  if (c->blocksize == 8) {
    uint64_t x = h_load64 (src);

    x = h_mix64 (x ^ k0) + k1;
    h_store64 (dst, h_mix64 (x));
  } else {
    uint64_t a = h_load64 (src);
    uint64_t b = h_load64 (src + 8);

    a = h_mix64 (a ^ k0 ^ h_mix64 (b + k1));
    b = h_mix64 (b ^ k1 ^ h_mix64 (a + k0));
    h_store64 (dst, a);
    h_store64 (dst + 8, b);
  }
}

/* "xor": E_K(x) = x ^ K, key length = block size.  Useless as a cipher and
** exactly what the subkey tests want: the encryption of the zero block is
** the key, so a test chooses L = CIPH_K(0^b) byte for byte. */
static int xor_setkey (struct crypto_cipher *c, const u8 *key, unsigned int keylen)
{
  if (keylen != c->blocksize)
    return -EINVAL;
  memcpy (c->ks, key, keylen);
  c->ks_n = keylen;
  return 0;
}

static void xor_encrypt (struct crypto_cipher *c, u8 *dst, const u8 *src)
{
  unsigned int i;

  for (i = 0; i < c->blocksize; i++)
    dst[i] = src[i] ^ c->ks[i];
}

typedef int  (*h_setkey_fn) (struct crypto_cipher *, const u8 *, unsigned int);
typedef void (*h_encrypt_fn) (struct crypto_cipher *, u8 *, const u8 *);

/* ---- one cmac(<child>) instance and one tfm on it ------------------- */

struct cmac_env {
  struct shash_instance *inst;  /* as cmac_create registered it */
  struct shash_alg      *alg;   /* &inst->alg */
  struct crypto_shash   *tfm;   /* exactly sizeof (tfm) + cra_ctxsize bytes */
  struct crypto_cipher   cipher;/* the child tfm cmac_init_tfm spawns */
  unsigned int           bs;
  struct rtattr         *tb[2]; /* never dereferenced: the hooks answer */
};

/* Forget every observation and set up a child algorithm of this block size. */
static void h_hooks_reset (unsigned int child_bs)
{
  memset (&hk, 0, sizeof hk);
  hk_slab.calls   = 0;
  hk_slab.fail_at = -1;
  hk_slab.live    = 0;
  hk.child_alg.cra_flags     = CRYPTO_ALG_TYPE_CIPHER;
  hk.child_alg.cra_blocksize = child_bs;
  hk.child_alg.cra_priority  = 100;
  snprintf (hk.child_alg.cra_name, sizeof hk.child_alg.cra_name, "toy");
  snprintf (hk.child_alg.cra_driver_name, sizeof hk.child_alg.cra_driver_name,
            "toy-generic");
  hk.child_name = hk.child_alg.cra_name;
}

/* Instantiate the template on a child of block size bs (8 or 16) and
** allocate one tfm, the way the crypto core would: cmac_create, then a
** zeroed tfm with cra_ctxsize bytes of context, then ->init_tfm.  The tfm
** and the instance are heap blocks of exactly the sizes cmac.c asked for. */
static void h_env_open (struct cmac_env *e, unsigned int bs,
                        h_setkey_fn setkey, h_encrypt_fn encrypt)
{
  int err;

  memset (e, 0, sizeof *e);
  h_hooks_reset (bs);
  e->bs = bs;
  e->cipher.blocksize = bs;
  e->cipher.setkey    = setkey;
  e->cipher.encrypt   = encrypt;

  err = cmac_create (&crypto_cmac_tmpl, e->tb);
  HEGEL_ASSERT (err == 0 && hk.registered != NULL,
                "cmac_create on a %u-byte block cipher: err %d, registered %p",
                bs, err, (void *) hk.registered);
  e->inst = hk.registered;
  e->alg  = &e->inst->alg;

  /* The driver below speaks the BLOCK_ONLY | FINAL_NONZERO protocol.  If
  ** cmac.c stops asking for it, the tests no longer apply: say so instead
  ** of reporting kernel bugs. */
  if ((e->alg->base.cra_flags & CRYPTO_AHASH_ALG_BLOCK_ONLY) == 0 ||
      (e->alg->base.cra_flags & CRYPTO_AHASH_ALG_FINAL_NONZERO) == 0)
    hegel_health_fail ("cmac_create no longer sets BLOCK_ONLY | FINAL_NONZERO: "
                       "the driver in common.h does not match the algorithm");

  /* A CMAC tag is one cipher block; the tests' digest buffers are sized
  ** on that (HK_MAX_BLOCK bytes at most). */
  HEGEL_ASSERT (e->alg->digestsize == bs, "cmac(%u-byte cipher) has digestsize %u",
                bs, e->alg->digestsize);

  /* crypto/api.c:505 allocates tfms with kzalloc: zeroed. */
  e->tfm = calloc (1, sizeof *e->tfm + e->alg->base.cra_ctxsize);
  if (e->tfm == NULL)
    hegel_health_fail ("out of memory allocating the tfm");
  e->tfm->base.__crt_alg = &e->alg->base;

  hk.spawn_cipher = &e->cipher;
  err = e->alg->init_tfm (e->tfm);
  HEGEL_ASSERT (err == 0, "cmac_init_tfm: err %d", err);
}

static void h_env_close (struct cmac_env *e)
{
  e->alg->exit_tfm (e->tfm);
  free (e->tfm);
  e->inst->free (e->inst);
  e->tfm  = NULL;
  e->inst = NULL;
  e->alg  = NULL;
}

/* The tfm context as bytes (struct cmac_tfm_ctx, then the two subkeys). */
static inline u8 *h_tfm_ctx (struct cmac_env *e)
{
  return crypto_shash_ctx (e->tfm);
}

/* K1 is the first block of ctx->consts, K2 the second (cmac.c's layout
** comment, and crypto_cmac_digest_finup's `consts + offset`). */
static inline const u8 *h_subkey (struct cmac_env *e, int which)
{
  struct cmac_tfm_ctx *ctx = crypto_shash_ctx (e->tfm);

  return (const u8 *) ctx->consts + (which == 2 ? e->bs : 0);
}

/* ---- the block-only driver ------------------------------------------
**
** crypto/shash.c crypto_shash_finup(), for an algorithm flagged
** CRYPTO_AHASH_ALG_BLOCK_ONLY | CRYPTO_AHASH_ALG_FINAL_NONZERO, makes only
** these calls into the algorithm (shash.c:142-172):
**
**   ->update (desc, src, n)  with n >= blocksize, src holding n message
**       bytes in order, and at least one more message byte not yet shown.
**       The algorithm consumes whole blocks from the front and returns the
**       number of bytes it left; the core shows those bytes again later.
**   ->finup (desc, src, n, out)  once, with the 1..blocksize bytes that
**       remain, or 0 bytes when the whole message is empty.
**
** The driver makes exactly such calls, choosing each n from the legal
** range, so it covers every call sequence the core can produce (one block
** from its buffer, or a caller's whole chunk minus one byte).  Every src is
** a heap copy of exactly n bytes and the desc context is a heap block of
** exactly ->descsize bytes: reading or writing past either is an ASan
** report. */

static struct shash_desc *h_desc_new (struct cmac_env *e)
{
  size_t             dsz = e->alg->descsize;
  struct shash_desc *d   = malloc (sizeof *d + dsz);

  if (d == NULL)
    hegel_health_fail ("out of memory allocating a shash_desc");
  /* A desc is caller memory (often stack): ->init gets it dirty. */
  memset (d->__ctx, 0xA5, dsz);
  d->tfm = e->tfm;
  return d;
}

/* Move the operational state to another address, as crypto_shash_export +
** crypto_shash_import do for an algorithm without ->export: a memcpy of the
** desc context (shash.c:218-220 and 267-269). */
static struct shash_desc *h_desc_move (struct cmac_env *e, struct shash_desc *d)
{
  size_t             dsz = e->alg->descsize;
  struct shash_desc *n   = malloc (sizeof *n + dsz);

  if (n == NULL)
    hegel_health_fail ("out of memory moving a shash_desc");
  n->tfm = d->tfm;
  memcpy (n->__ctx, d->__ctx, dsz);
  free (d);
  return n;
}

/* One ->update call on n bytes at p (bs <= n, and the caller keeps at least
** one later byte back).  Returns how many bytes were consumed. */
static size_t h_update (struct cmac_env *e, struct shash_desc *d,
                        const u8 *p, size_t n)
{
  u8  *copy = malloc (n);
  int  left;

  if (copy == NULL)
    hegel_health_fail ("out of memory copying an update chunk");
  memcpy (copy, p, n);
  left = e->alg->update (d, copy, (unsigned int) n);
  free (copy);

  /* shash.c:152-158: a negative return is an error; otherwise it is the
  ** unconsumed tail.  The core's loop needs progress, and a block-only
  ** algorithm only ever takes whole blocks. */
  HEGEL_ASSERT (left >= 0 && (size_t) left < n,
                "->update (len %zu) returned %d: no progress or an error", n, left);
  HEGEL_ASSERT ((n - (size_t) left) % e->bs == 0,
                "->update (len %zu) consumed %zu bytes: not whole %u-byte blocks",
                n, n - (size_t) left, e->bs);
  return n - (size_t) left;
}

/* The ->finup call on the last n bytes (0 only for an empty message).  out
** receives ->digestsize bytes, through a heap block of exactly that size. */
static void h_finup (struct cmac_env *e, struct shash_desc *d,
                     const u8 *p, size_t n, u8 *out)
{
  size_t  dg   = e->alg->digestsize;
  u8     *copy = malloc (n);            /* n == 0: a zero-size block */
  u8     *mac  = malloc (dg);
  int     err;

  if (mac == NULL || (copy == NULL && n != 0))
    hegel_health_fail ("out of memory in the finup driver");
  if (n != 0)
    memcpy (copy, p, n);
  err = e->alg->finup (d, copy, (unsigned int) n, mac);
  HEGEL_ASSERT (err == 0, "->finup (len %zu) returned %d", n, err);
  memcpy (out, mac, dg);
  free (mac);
  free (copy);
}

/* One message in flight on a tfm. */
struct h_stream {
  struct shash_desc *d;
  const u8          *msg;
  size_t             len;
  size_t             pos;       /* bytes consumed by ->update so far */
  int                done;
};

static void h_stream_begin (struct cmac_env *e, struct h_stream *s,
                            const u8 *msg, size_t len)
{
  int err;

  s->d    = h_desc_new (e);
  s->msg  = msg;
  s->len  = len;
  s->pos  = 0;
  s->done = 0;
  err = e->alg->init (s->d);
  HEGEL_ASSERT (err == 0, "->init returned %d", err);
}

/* The next call of the stream: an ->update of n bytes while more than one
** block remains (n from tc, or the longest legal n when tc is NULL), else
** the ->finup, which writes the digest to out and frees the desc. */
static void h_stream_step (struct cmac_env *e, hegel_testcase *tc,
                           struct h_stream *s, u8 *out)
{
  size_t rem = s->len - s->pos;

  if (rem > e->bs) {
    size_t n = rem - 1;

    if (tc != NULL)
      n = hegel_draw_usize (tc, e->bs, rem - 1);
    s->pos += h_update (e, s->d, s->msg + s->pos, n);
  } else {
    h_finup (e, s->d, s->msg + s->pos, rem, out);
    free (s->d);
    s->d    = NULL;
    s->done = 1;
  }
}

/* init, updates, finup for one message.  tc NULL: the fewest calls. */
static void h_digest (struct cmac_env *e, hegel_testcase *tc,
                      const u8 *msg, size_t len, u8 *out)
{
  struct h_stream s;

  h_stream_begin (e, &s, msg, len);
  while (!s.done)
    h_stream_step (e, tc, &s, out);
}

/* ---- the model: CMAC as NIST SP 800-38B writes it --------------------
**
** Byte arrays and one bit shift at a time; the whole message in hand.  No
** 64-bit words, no streaming, no in-place chaining: nothing shared with
** cmac.c but the standard. */

/* out = in * x in GF(2^b), b = 8 * bs: shift left one bit, and if a bit
** fell off the top, xor R_b into the low end (SP 800-38B section 5.3:
** R_128 = 0^120 10000111, R_64 = 0^59 11011). */
static void m_double (u8 *out, const u8 *in, unsigned int bs)
{
  unsigned int i;
  unsigned int top = in[0] >> 7;

  for (i = 0; i < bs; i++) {
    unsigned int next = (i + 1 < bs) ? (unsigned int) (in[i + 1] >> 7) : 0;

    out[i] = (u8) (((unsigned int) in[i] << 1) | next);
  }
  if (top)
    out[bs - 1] ^= (bs == 16) ? 0x87 : 0x1B;
}

/* SP 800-38B section 6.1 from L = CIPH_K(0^b). */
static void m_subkeys (const u8 *L, unsigned int bs, u8 *K1, u8 *K2)
{
  m_double (K1, L, bs);
  m_double (K2, K1, bs);
}

/* SP 800-38B section 6.2, on a cipher of its own keyed with (key, keylen):
** the model never looks at what cmac.c did to the tfm's child. */
static int m_cmac (h_setkey_fn setkey, h_encrypt_fn encrypt, unsigned int bs,
                   const u8 *key, unsigned int keylen,
                   const u8 *msg, size_t len, u8 *mac)
{
  static struct crypto_cipher mc;       /* static: 300 bytes, zeroed below */
  u8     zero[HK_MAX_BLOCK] = { 0 };
  u8     L[HK_MAX_BLOCK], K1[HK_MAX_BLOCK], K2[HK_MAX_BLOCK];
  u8     c[HK_MAX_BLOCK] = { 0 }, x[HK_MAX_BLOCK], last[HK_MAX_BLOCK];
  size_t nblocks, i, tail;
  unsigned int j;
  int    err;

  memset (&mc, 0, sizeof mc);
  mc.blocksize = bs;
  err = setkey (&mc, key, keylen);
  if (err)
    return err;

  encrypt (&mc, L, zero);
  m_subkeys (L, bs, K1, K2);

  /* Step 2-4: n blocks, the last one complete or padded with 10...0. */
  nblocks = (len == 0) ? 1 : (len + bs - 1) / bs;
  tail    = len - (nblocks - 1) * bs;   /* bytes in the last block: 0..bs */
  memset (last, 0, sizeof last);
  if (tail != 0)
    memcpy (last, msg + (nblocks - 1) * bs, tail);
  if (tail == bs) {
    for (j = 0; j < bs; j++)
      last[j] ^= K1[j];
  } else {
    last[tail] = 0x80;
    for (j = 0; j < bs; j++)
      last[j] ^= K2[j];
  }

  /* Step 5-6: CBC over the blocks, zero IV. */
  for (i = 0; i + 1 < nblocks; i++) {
    for (j = 0; j < bs; j++)
      x[j] = c[j] ^ msg[i * bs + j];
    encrypt (&mc, c, x);
  }
  for (j = 0; j < bs; j++)
    x[j] = c[j] ^ last[j];
  encrypt (&mc, mac, x);
  return 0;
}

/* ---- generators ------------------------------------------------------ */

/* A message length that sits on a block boundary half of the time: k
** blocks, one byte less, or one byte more (0, bs - 1, bs, bs + 1, ...);
** anywhere in 0..max otherwise. */
static size_t h_draw_len (hegel_testcase *tc, unsigned int bs, int max_blocks)
{
  if (hegel_draw_bool (tc)) {
    int k     = hegel_draw_int (tc, 0, max_blocks);
    int delta = hegel_draw_int (tc, -1, 1);
    int len   = k * (int) bs + delta;

    return (size_t) (len < 0 ? 0 : len);
  }
  return (size_t) hegel_draw_int (tc, 0, max_blocks * (int) bs + 1);
}

/* n arbitrary bytes in case memory (never NULL, even for n == 0). */
static u8 *h_draw_buf (hegel_testcase *tc, size_t n)
{
  u8 *p = hegel_alloc (tc, n ? n : 1);

  if (n != 0) {
    int got = hegel_draw_bytes (tc, (int) n, (int) n, p, (int) n);

    if (got != (int) n)
      hegel_health_fail ("hegel_draw_bytes returned a short buffer");
  }
  return p;
}

static void h_hex (char *dst, size_t cap, const u8 *p, size_t n)
{
  size_t i, o = 0;

  dst[0] = '\0';
  for (i = 0; i < n && o + 3 <= cap; i++)
    o += (size_t) snprintf (dst + o, cap - o, "%02x", p[i]);
}

#endif /* CMAC_COMMON_H */
