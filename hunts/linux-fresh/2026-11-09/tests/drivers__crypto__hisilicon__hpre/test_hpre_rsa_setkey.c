/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* hpre_rsa_setpubkey / hpre_rsa_setprivkey (hpre_crypto.c) against a model, over a
** sequence of 1-4 key loads on one tfm, then hpre_rsa_exit_tfm.
** Per load (keys shaped like crypto/rsa_helper.c's decoder output):
**   - return value: 0 when the stripped modulus is not 128/256/384/512 bytes (software
**     fallback, ctx->fallback set, no DMA buffer kept); otherwise -EINVAL iff e or d
**     (stripped) is empty or longer than the modulus, or a CRT field is empty or longer
**     than half of it; else 0 with ctx->fallback cleared;
**   - layout on success (struct hpre_rsa_ctx comments): pubkey = e right-aligned in
**     key_sz bytes, then n; prikey = d right-aligned, then n; crt_prikey = dq, dp, q,
**     p, qinv, each right-aligned in key_sz/2 bytes; crt_g2_mode == CRT key;
**   - DMA: exactly the buffers of the current key are live (none after an error),
**     every free matches its allocation (checked by the harness);
**   - hpre_rsa_max_size: key_sz on hardware, the software size on fallback.
** After exit: no DMA buffer live, the software tfm freed once. */
#include "hpre_harness.h"
#include "hpre_rsa_gen.h"

static void
check_load (hegel_testcase *tc, struct crypto_akcipher *tfm, const rsa_case *k, int ret)
{
  struct hpre_ctx *ctx = akcipher_tfm_ctx (tfm);
  HEGEL_ASSERT (ret == k->expect, "setkey returned %d, model %d", ret, k->expect);
  if (ret == 0 && !k->supported) {
    HEGEL_ASSERT (ctx->fallback, "unsupported size %d without fallback", k->key_sz);
    HEGEL_ASSERT (dma_live () == 0, "%d DMA buffers kept for a software key", dma_live ());
    HEGEL_ASSERT (hpre_rsa_max_size (tfm) == 0x4321, "max_size not the software one");
    return;
  }
  if (ret != 0) {
    HEGEL_ASSERT (dma_live () == 0, "%d DMA buffers live after a failed setkey",
                  dma_live ());
    HEGEL_ASSERT (!ctx->rsa.pubkey && !ctx->rsa.prikey && !ctx->rsa.crt_prikey,
                  "key pointer left after a failed setkey");
    return;
  }
  size_t ks = (size_t) k->key_sz, half = ks / 2;
  HEGEL_ASSERT (!ctx->fallback, "hardware key but fallback set");
  HEGEL_ASSERT (ctx->key_sz == ks, "ctx->key_sz %u, expected %zu", ctx->key_sz, ks);
  HEGEL_ASSERT (hpre_rsa_max_size (tfm) == ks, "max_size %u", hpre_rsa_max_size (tfm));
  const u8 *pub = (const u8 *) ctx->rsa.pubkey;
  HEGEL_ASSERT (pub != NULL, "no pubkey buffer");
  HEGEL_ASSERT (rsa_right_aligned (pub, ks, k->val[F_E], k->val_len[F_E]),
                "pubkey: e not right-aligned in the low half");
  HEGEL_ASSERT (memcmp (pub + ks, k->val[F_N], ks) == 0, "pubkey: n not in the high half");
  int want_live = 1;
  if (k->priv) {
    const u8 *pri = (const u8 *) ctx->rsa.prikey;
    HEGEL_ASSERT (pri != NULL, "no prikey buffer");
    HEGEL_ASSERT (rsa_right_aligned (pri, ks, k->val[F_D], k->val_len[F_D]),
                  "prikey: d not right-aligned");
    HEGEL_ASSERT (memcmp (pri + ks, k->val[F_N], ks) == 0, "prikey: n not after d");
    want_live++;
    HEGEL_ASSERT (ctx->crt_g2_mode == k->crt, "crt_g2_mode %d, CRT key %d",
                  ctx->crt_g2_mode, k->crt);
    if (k->crt) {
      static const int order[5] = { F_DQ, F_DP, F_Q, F_P, F_QINV };
      const u8 *crt = (const u8 *) ctx->rsa.crt_prikey;
      HEGEL_ASSERT (crt != NULL, "CRT key without crt_prikey");
      for (int i = 0; i < 5; i++)
        HEGEL_ASSERT (rsa_right_aligned (crt + i * half, half, k->val[order[i]],
                                         k->val_len[order[i]]),
                      "crt_prikey slot %d wrong", i);
      want_live++;
    } else {
      HEGEL_ASSERT (ctx->rsa.crt_prikey == NULL, "N-CRT key with crt_prikey");
    }
  } else {
    HEGEL_ASSERT (ctx->rsa.prikey == NULL, "public key load left a prikey");
  }
  HEGEL_ASSERT (dma_live () == want_live, "%d DMA buffers live, expected %d", dma_live (),
                want_live);
}

static void
test_rsa_setkey (hegel_testcase *tc)
{
  struct crypto_akcipher *tfm = rsa_tfm_new (tc);
  int n = HEGEL_DRAW_INT (1, 4);
  for (int i = 0; i < n; i++) {
    bool priv = HEGEL_DRAW_BOOL ();
    rsa_case k;
    rsa_case_draw (tc, &k, priv, false);
    int ret = priv ? hpre_rsa_setprivkey (tfm, "ber", 3) : hpre_rsa_setpubkey (tfm, "ber", 3);
    check_load (tc, tfm, &k, ret);
  }
  hpre_rsa_exit_tfm (tfm);
  HEGEL_ASSERT (dma_live () == 0, "%d DMA buffers leaked by exit", dma_live ());
  HEGEL_ASSERT (stub_soft_akc_frees == 1 && stub_soft_akc_allocs == 1,
                "software tfm allocs %d frees %d", stub_soft_akc_allocs, stub_soft_akc_frees);
}

int
main (void)
{
  hegel_run_test_n (test_rsa_setkey, 1500);
  return 0;
}
