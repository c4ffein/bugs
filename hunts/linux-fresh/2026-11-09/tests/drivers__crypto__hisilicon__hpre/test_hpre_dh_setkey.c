/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* hpre_dh_set_secret (hpre_crypto.c) on well-formed secrets, encoded by the real
** crypto_dh_encode_key and decoded by the real crypto_dh_decode_key
** (crypto/dh_helper.c), over a sequence of 1-3 loads on one tfm, then exit.
** Per load, against a model:
**   - p_size*8 in {768,1024,1536,2048,3072,4096}: returns 0, fallback cleared,
**     key_sz == p_size, xa_p = key right-aligned in p_size bytes, then p; if g is the
**     single byte 2: crt_g2_mode and no g buffer, else g right-aligned in p_size bytes;
**     max_size == p_size; exactly 1 or 2 DMA buffers live;
**   - any other p_size: fallback set, the software tfm got exactly (buf, len).
** After exit: no DMA buffer live, the software tfm freed. */
#include "hpre_harness.h"

static bool
dh_size_ok (unsigned int p)
{
  unsigned int b = p * 8;
  return p < (1u << 29) && (b == 768 || b == 1024 || b == 1536 || b == 2048 || b == 3072
                            || b == 4096);
}

static void
test_dh_setkey (hegel_testcase *tc)
{
  static const unsigned int sizes[] = { 96, 128, 192, 256, 384, 512 };
  struct crypto_kpp *tfm = hegel_alloc (tc, sizeof *tfm);
  tfm->ctx = hegel_alloc (tc, sizeof (struct hpre_ctx));
  tfm->alg_name = "dh";
  if (hpre_dh_init_tfm (tfm))
    hegel_health_fail ("hpre_dh_init_tfm failed");
  struct hpre_ctx *ctx = kpp_tfm_ctx (tfm);
  /* hardware keys still held from an earlier load (the soft path keeps them) */
  int held = 0;

  int nloads = HEGEL_DRAW_INT (1, 3);
  for (int l = 0; l < nloads; l++) {
    struct dh p;
    memset (&p, 0, sizeof p);
    p.p_size = HEGEL_DRAW_INT (0, 4) ? sizes[HEGEL_DRAW_INT (0, 5)]
                                     : (unsigned int) HEGEL_DRAW_INT (1, 600);
    p.key_size = HEGEL_DRAW_BOOL () ? p.p_size : (unsigned int) HEGEL_DRAW_INT (0, p.p_size);
    bool g2 = HEGEL_DRAW_INT (0, 2) == 0;
    p.g_size = g2 ? 1 : (unsigned int) HEGEL_DRAW_INT (0, p.p_size);
    u8 *key = hegel_alloc (tc, p.key_size + 1), *pp = hegel_alloc (tc, p.p_size);
    u8 *g = hegel_alloc (tc, p.g_size + 1);
    hegel_draw_bytes (tc, p.key_size, p.key_size, key, p.key_size + 1);
    hegel_draw_bytes (tc, p.p_size, p.p_size, pp, p.p_size);
    pp[0] |= 0x80;                         /* p != 0 and full width */
    if (g2)
      g[0] = 2;
    else
      hegel_draw_bytes (tc, p.g_size, p.g_size, g, p.g_size + 1);
    p.key = key; p.p = pp; p.g = g;
    bool is_g2 = p.g_size == 1 && g[0] == 2;

    unsigned int len = crypto_dh_key_len (&p);
    char *buf = malloc (len);
    if (crypto_dh_encode_key (buf, len, &p))
      hegel_health_fail ("crypto_dh_encode_key rejected a well-formed secret");

    char msg[120];
    snprintf (msg, sizeof msg, "load %d: p_size=%u key_size=%u g_size=%u g2=%d", l,
              p.p_size, p.key_size, p.g_size, is_g2);
    hegel_note (tc, msg);

    stub_soft_set_secret_calls = 0;
    int ret = hpre_dh_set_secret (tfm, buf, len);

    if (dh_size_ok (p.p_size)) {
      unsigned int sz = p.p_size;
      HEGEL_ASSERT (ret == 0, "supported p_size %u: returned %d", sz, ret);
      HEGEL_ASSERT (!ctx->fallback, "hardware secret but fallback set");
      HEGEL_ASSERT (ctx->key_sz == sz, "key_sz %u, p_size %u", ctx->key_sz, sz);
      HEGEL_ASSERT (hpre_dh_max_size (tfm) == sz, "max_size %u", hpre_dh_max_size (tfm));
      const u8 *xa = (const u8 *) ctx->dh.xa_p;
      HEGEL_ASSERT (xa != NULL, "no xa_p");
      for (unsigned int i = 0; i < sz - p.key_size; i++)
        HEGEL_ASSERT (xa[i] == 0, "xa_p: padding byte %u not zero", i);
      HEGEL_ASSERT (memcmp (xa + sz - p.key_size, key, p.key_size) == 0,
                    "xa_p: key not right-aligned");
      HEGEL_ASSERT (memcmp (xa + sz, pp, sz) == 0, "xa_p: p not in the high half");
      HEGEL_ASSERT (ctx->crt_g2_mode == is_g2, "crt_g2_mode %d, g==2 %d", ctx->crt_g2_mode,
                    is_g2);
      if (is_g2) {
        HEGEL_ASSERT (ctx->dh.g == NULL, "g buffer allocated in g2 mode");
      } else {
        const u8 *gb = (const u8 *) ctx->dh.g;
        HEGEL_ASSERT (gb != NULL, "no g buffer");
        for (unsigned int i = 0; i < sz - p.g_size; i++)
          HEGEL_ASSERT (gb[i] == 0, "g: padding byte %u not zero", i);
        HEGEL_ASSERT (memcmp (gb + sz - p.g_size, g, p.g_size) == 0,
                      "g not right-aligned");
      }
      held = is_g2 ? 1 : 2;
      HEGEL_ASSERT (dma_live () == held, "%d DMA buffers live, expected %d", dma_live (),
                    held);
    } else {
      HEGEL_ASSERT (ret == 0, "software path returned %d (soft stub returns 0)", ret);
      HEGEL_ASSERT (ctx->fallback, "unsupported p_size %u without fallback", p.p_size);
      HEGEL_ASSERT (stub_soft_set_secret_calls == 1 && stub_soft_set_secret_buf == buf
                    && stub_soft_set_secret_len == len,
                    "software tfm not handed the secret (%d calls)",
                    stub_soft_set_secret_calls);
      HEGEL_ASSERT (hpre_dh_max_size (tfm) == 0x1234, "max_size not the software one");
      HEGEL_ASSERT (dma_live () == held, "%d DMA buffers live, expected %d (earlier key)",
                    dma_live (), held);
    }
    free (buf);
  }
  hpre_dh_exit_tfm (tfm);
  HEGEL_ASSERT (dma_live () == 0, "%d DMA buffers leaked by exit", dma_live ());
  HEGEL_ASSERT (stub_soft_kpp_frees == 1, "software tfm freed %d times", stub_soft_kpp_frees);
}

int
main (void)
{
  hegel_run_test_n (test_dh_setkey, 1000);
  return 0;
}
