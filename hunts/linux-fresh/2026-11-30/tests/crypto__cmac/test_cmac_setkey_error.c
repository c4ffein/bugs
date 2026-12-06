/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    crypto/cmac.c  crypto_cmac_digest_setkey()
** Property:  when the child cipher rejects the key, setkey returns the
**            child's error unchanged and encrypts nothing under that key;
**            a later accepted key leaves the tfm exactly as a fresh setkey
**            would (subkeys and digests equal the model's).
** Contract:  crypto/shash.c:50-64 crypto_shash_setkey(): the algorithm's
**            return value is what the caller gets, and only a zero return
**            clears CRYPTO_TFM_NEED_KEY, so a swallowed error would mark a
**            tfm with no usable key as ready.  include/crypto/hash.h, @setkey:
**            ".setkey() can be called multiple times during the existence of
**            the transformation object".  cmac.c:47-49.
** Inputs:    block size 8 or 16; an optional good key first; then a key the
**            child refuses, either naturally (the xor child wants exactly one
**            block of key: any other length 0..40 is -EINVAL) or with an
**            injected errno; then optionally a good key and a message.
** Would catch: a setkey that returns 0 after the child said no; one that
**            maps every failure to a single errno; subkeys derived before the
**            child's verdict is checked; a failed setkey that leaves the tfm
**            unable to take a good key afterwards.
** Artifact risk: the injected errnos come from the hook in
**            shim/cmac_kapi.h (crypto_cipher_setkey), not from a real
**            cipher; real ciphers return -EINVAL for a bad length
**            (crypto/cipher.c), the others stand for a driver's failure. */

#include "common.h"

static const int injected[] = { -EINVAL, -ENOMEM, -EIO, -EAGAIN, -ENOKEY, -1, -4095 };
#define N_INJECTED ((int) (sizeof injected / sizeof injected[0]))

static void test_setkey_error (hegel_testcase *tc)
{
  struct cmac_env e;
  unsigned int    bs     = hegel_draw_bool (tc) ? 16 : 8;
  int             before = hegel_draw_bool (tc);        /* a good key first */
  int             inject = hegel_draw_bool (tc);        /* else: a bad length */
  int             after  = hegel_draw_bool (tc);        /* a good key afterwards */
  u8              good1[16], good2[16];
  u8             *bad;
  unsigned int    badlen;
  int             want_err, err;
  unsigned long   n_enc;
  char            note[96];

  if (hegel_draw_bytes (tc, (int) bs, (int) bs, good1, (int) bs) != (int) bs ||
      hegel_draw_bytes (tc, (int) bs, (int) bs, good2, (int) bs) != (int) bs)
    hegel_health_fail ("hegel_draw_bytes returned a short buffer");

  if (inject) {
    badlen   = bs;
    want_err = injected[hegel_draw_int (tc, 0, N_INJECTED - 1)];
  } else {
    /* any length but bs: 0..bs-1, or bs+1..40 */
    badlen = (unsigned int) hegel_draw_int (tc, 0, 39);
    if (badlen >= bs)
      badlen++;
    want_err = -EINVAL;
  }
  bad = h_draw_buf (tc, badlen);

  snprintf (note, sizeof note, "bs=%u before=%d inject=%d badlen=%u want_err=%d after=%d",
            bs, before, inject, badlen, want_err, after);
  hegel_note (tc, note);

  h_env_open (&e, bs, xor_setkey, xor_encrypt);

  if (before) {
    err = e.alg->setkey (e.tfm, good1, bs);
    HEGEL_ASSERT (err == 0, "first setkey returned %d", err);
  }

  /* The refused key. */
  n_enc = e.cipher.n_encrypt;
  if (inject)
    e.cipher.setkey_err = want_err;
  err = e.alg->setkey (e.tfm, bad, badlen);
  e.cipher.setkey_err = 0;
  HEGEL_ASSERT_EQ (err, want_err, "setkey must hand back the child's error");
  HEGEL_ASSERT_EQ (e.cipher.n_encrypt, n_enc,
                   "a block was encrypted under a key the child refused");

  if (after) {
    u8     want1[16], want2[16], got[16], want[16];
    size_t len = h_draw_len (tc, bs, 3);
    u8    *msg = h_draw_buf (tc, len);

    err = e.alg->setkey (e.tfm, good2, bs);
    HEGEL_ASSERT (err == 0, "setkey after a refused key returned %d", err);

    /* xor child: L = CIPH_K(0) = K */
    m_subkeys (good2, bs, want1, want2);
    HEGEL_ASSERT_BYTES_EQ (h_subkey (&e, 1), want1, bs, "K1 after a refused key");
    HEGEL_ASSERT_BYTES_EQ (h_subkey (&e, 2), want2, bs, "K2 after a refused key");

    h_digest (&e, tc, msg, len, got);
    if (m_cmac (xor_setkey, xor_encrypt, bs, good2, bs, msg, len, want) != 0)
      hegel_health_fail ("the model could not key its cipher");
    HEGEL_ASSERT_BYTES_EQ (got, want, bs, "digest after a refused key (len %zu)", len);
  }

  h_env_close (&e);
  HEGEL_ASSERT_EQ (hk_slab.live, 0, "allocations left after the instance was freed");
}

int main (void)
{
  hegel_run_test_n (test_setkey_error, 1500);
  return 0;
}
