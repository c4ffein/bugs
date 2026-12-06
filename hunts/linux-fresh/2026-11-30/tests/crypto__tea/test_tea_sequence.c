/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    crypto/tea.c  all eight cipher functions, through three live
**            transforms ("tea", "xtea", "xeta") used in an interleaved
**            sequence of setkey / encrypt / decrypt calls
** Property:  the ciphers are stateless apart from the key:
**              (1) an encrypt or decrypt leaves every transform's context,
**                  its own included, byte for byte as it was;
**              (2) a setkey changes no context but its own transform's;
**              (3) whatever came before, each block operation returns what
**                  the model returns for (algorithm, the key last set on
**                  that transform, block).
** Contract:  include/linux/crypto.h:243-245 (@cia_encrypt "shall not modify
**            the transformation context, as this function may be called in
**            parallel with the same transformation object"; :246-247 the
**            same for @cia_decrypt); :218-224 (@cia_setkey "can be called
**            multiple times during the existence of the transformation
**            object").  One transform serves many requests: crypto/ecb.c:22
**            calls the block function once per block of a request with the
**            same tfm, crypto/testmgr.c:2754 re-keys it between vectors.
** Inputs:    three initial keys, then 1..40 operations: a transform 0..2,
**            a kind (setkey 1/5, encrypt 2/5, decrypt 2/5) and a key or a
**            block (words at edge values half the time)
** Would catch: working state (a running sum, a cached word) parked in the
**            context by a block function; module-level state shared by
**            transforms; "xeta" and "xtea", which share xtea_setkey and
**            struct xtea_ctx, disturbing one another; an output that
**            depends on earlier blocks or on an earlier key
** Artifact risk: (1) and (2) need no oracle.  (3) uses the model of
**            common.h as oracle: see the artifact note in test_tea_model.c,
**            which is the single-operation form of (3). */
#include "common.h"

#define MAX_OPS 40

static void test_sequence (hegel_testcase *tc)
{
  struct crypto_alg *alg[TT_NALGS];
  struct crypto_tfm *tfm[TT_NALGS];
  uint8_t           *snap[TT_NALGS];              /* each context before the operation */
  uint8_t            cur_key[TT_NALGS][TT_KEY];   /* the model's state: the key last set */
  uint64_t           op_label = hegel_label ("linux.crypto.tea.op");
  char               line[96];

  for (int a = 0; a < TT_NALGS; a++) {
    alg[a]  = tt_alg_checked (a);
    tfm[a]  = tt_tfm_new (alg[a]);
    snap[a] = hegel_alloc (tc, (size_t) alg[a]->cra_ctxsize + 1);

    tt_draw_key (tc, cur_key[a]);
    snprintf (line, sizeof line, "initial key of %s", tt_names[a]);
    tt_note_hex (tc, line, cur_key[a], TT_KEY);

    uint8_t *k = tt_exact (cur_key[a], TT_KEY, 0);
    HEGEL_ASSERT_EQ (tt_setkey (tfm[a], k), 0, "%s: initial setkey", tt_names[a]);
    tt_exact_free (k, 0);
  }

  int n_ops = hegel_draw_int (tc, 1, MAX_OPS);

  for (int i = 0; i < n_ops; i++) {
    uint8_t data[TT_KEY];    /* a key (TT_KEY bytes) or a block (the first TT_BLOCK) */

    hegel_start_span (tc, op_label);
    int a    = hegel_draw_int (tc, 0, TT_NALGS - 1);
    int kind = hegel_draw_int (tc, 0, 4);         /* 0 setkey, 1-2 encrypt, 3-4 decrypt */
    if (kind == 0)
      tt_draw_key (tc, data);
    else
      tt_draw_block (tc, data);
    hegel_stop_span (tc, 0);

    const char *what = kind == 0 ? "setkey" : kind <= 2 ? "encrypt" : "decrypt";
    snprintf (line, sizeof line, "op %d: %s %s", i, tt_names[a], what);
    tt_note_hex (tc, line, data, kind == 0 ? TT_KEY : TT_BLOCK);

    for (int b = 0; b < TT_NALGS; b++)
      memcpy (snap[b], crypto_tfm_ctx (tfm[b]), alg[b]->cra_ctxsize);

    if (kind == 0) {
      uint8_t *k = tt_exact (data, TT_KEY, 0);
      HEGEL_ASSERT_EQ (tt_setkey (tfm[a], k), 0, "op %d: %s setkey", i, tt_names[a]);
      tt_exact_free (k, 0);
      memcpy (cur_key[a], data, TT_KEY);
    } else {
      bool     enc = kind <= 2;
      uint8_t  want[TT_BLOCK];
      uint8_t *src = tt_exact (data, TT_BLOCK, 0);
      uint8_t *dst = tt_exact (NULL, TT_BLOCK, 0);

      tt_crypt (tfm[a], enc, dst, src);
      tt_model_crypt (a, enc, cur_key[a], data, want);
      HEGEL_ASSERT_BYTES_EQ (dst, want, TT_BLOCK,
                             "op %d: %s %s differs from the model under the key last set", i,
                             tt_names[a], what);
      tt_exact_free (dst, 0);
      tt_exact_free (src, 0);
    }

    for (int b = 0; b < TT_NALGS; b++) {
      if (kind == 0 && b == a)
        continue;    /* a setkey may, and must, rewrite its own context */
      HEGEL_ASSERT_BYTES_EQ (crypto_tfm_ctx (tfm[b]), snap[b], alg[b]->cra_ctxsize,
                             "op %d (%s %s) changed the context of the %s transform", i,
                             tt_names[a], what, tt_names[b]);
    }
  }

  for (int a = 0; a < TT_NALGS; a++)
    tt_tfm_free (tfm[a]);
}

int main (void)
{
  tt_module_init ();
  hegel_run_test_n (test_sequence, 1000);
  return tt_module_exit ();
}
