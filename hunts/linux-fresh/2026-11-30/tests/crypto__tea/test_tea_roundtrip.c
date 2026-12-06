/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    crypto/tea.c  tea_setkey(), tea_encrypt(), tea_decrypt(),
**            xtea_setkey(), xtea_encrypt(), xtea_decrypt(), xeta_encrypt(),
**            xeta_decrypt(), reached through the registered tea_algs[] entries
** Property:  for each of "tea", "xtea", "xeta", every 16-byte key and every
**            8-byte block b:  D_k (E_k (b)) == b  and  E_k (D_k (b)) == b,
**            with encryption and decryption done by two separately keyed
**            transforms (the two ends of a link)
** Contract:  include/linux/crypto.h:246-247 (@cia_decrypt: "a reverse
**            counterpart to @cia_encrypt"); crypto/ecb.c:42 and :53 hand
**            cia_encrypt / cia_decrypt to the same block loop; the crypto
**            self-test runs every vector both ways, ptext -> ctext through
**            encrypt and ctext -> ptext through decrypt
**            (crypto/testmgr.c:2739-2740, :2771-2778)
** Inputs:    alg 0..2; key: 4 words, block: 2 words, each word an edge value
**            (0, 1, 2^31 +- 1, 2^32 - 1, delta, -delta, ...) half the time,
**            any 32-bit value otherwise.  Every byte string is a valid key
**            and block.
** Would catch: a decrypt loop whose starting sum or stop condition does not
**            mirror the encrypt loop (tea.c:96, :151, :153, :191); the key
**            word index of one half-round differing between the two
**            directions (tea.c:134/:156, :136/:154); state left in one
**            transform's context that the other does not have
** Artifact risk: none known.  A consistent but wrong pair (E, D) passes
**            here: test_tea_model.c covers that. */
#include "common.h"

static void test_roundtrip (hegel_testcase *tc)
{
  int     which = hegel_draw_int (tc, 0, TT_NALGS - 1);
  uint8_t key[TT_KEY], block[TT_BLOCK];

  tt_draw_key (tc, key);
  tt_draw_block (tc, block);

  hegel_note (tc, tt_names[which]);
  tt_note_hex (tc, "key", key, TT_KEY);
  tt_note_hex (tc, "block", block, TT_BLOCK);

  struct crypto_alg *alg   = tt_alg_checked (which);
  struct crypto_tfm *tfm_e = tt_tfm_new (alg);
  struct crypto_tfm *tfm_d = tt_tfm_new (alg);
  uint8_t           *k_e   = tt_exact (key, TT_KEY, 0);
  uint8_t           *k_d   = tt_exact (key, TT_KEY, 0);
  uint8_t           *in    = tt_exact (block, TT_BLOCK, 0);
  uint8_t           *mid   = tt_exact (NULL, TT_BLOCK, 0);
  uint8_t           *out   = tt_exact (NULL, TT_BLOCK, 0);

  HEGEL_ASSERT_EQ (tt_setkey (tfm_e, k_e), 0, "%s: setkey of a 16-byte key", tt_names[which]);
  HEGEL_ASSERT_EQ (tt_setkey (tfm_d, k_d), 0, "%s: setkey of a 16-byte key", tt_names[which]);

  /* decrypt (encrypt (b)) == b */
  tt_encrypt (tfm_e, mid, in);
  tt_decrypt (tfm_d, out, mid);
  HEGEL_ASSERT_BYTES_EQ (out, block, TT_BLOCK, "%s: decrypt (encrypt (block)) != block",
                         tt_names[which]);

  /* encrypt (decrypt (b)) == b: the same block taken as a ciphertext */
  tt_decrypt (tfm_d, mid, in);
  tt_encrypt (tfm_e, out, mid);
  HEGEL_ASSERT_BYTES_EQ (out, block, TT_BLOCK, "%s: encrypt (decrypt (block)) != block",
                         tt_names[which]);

  tt_exact_free (out, 0);
  tt_exact_free (mid, 0);
  tt_exact_free (in, 0);
  tt_exact_free (k_d, 0);
  tt_exact_free (k_e, 0);
  tt_tfm_free (tfm_d);
  tt_tfm_free (tfm_e);
}

int main (void)
{
  tt_module_init ();
  hegel_run_test_n (test_roundtrip, 2000);
  return tt_module_exit ();
}
