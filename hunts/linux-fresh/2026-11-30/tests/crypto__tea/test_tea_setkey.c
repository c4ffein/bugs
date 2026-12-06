/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    crypto/tea.c  tea_setkey(), xtea_setkey() (the cia_setkey of
**            "tea", "xtea" and "xeta"), observed through encrypt / decrypt
** Property:  (1) each algorithm declares cia_min_keysize == cia_max_keysize
**                == 16, the 16 bytes its setkey reads without looking at
**                key_len (tea.c:47-50, :115-118);
**            (2) setkey of a 16-byte key returns 0, reads only those 16
**                bytes and does not write them;
**            (3) re-keying replaces the key completely: a transform keyed
**                with k1 and then k2 encrypts and decrypts exactly like a
**                fresh transform keyed with k2;
**            (4) the key is copied: wiping and freeing the caller's key
**                buffer after setkey changes nothing.
** Contract:  include/linux/crypto.h:218-225 (@cia_setkey: stores the key in
**            the transformation context, "can be called multiple times
**            during the existence of the transformation object", and is
**            "responsible for checking the key length": tea.c delegates
**            that to crypto/cipher.c:48, which rejects every length outside
**            min..max before the call).  Callers: crypto/testmgr.c:2754
**            re-keys one transform for every vector; crypto/cipher.c:36-37
**            frees its aligned copy of the key right after cia_setkey.
** Inputs:    alg 0..2, two keys and two blocks (words at edge values half
**            the time), a byte offset 0..7 for the key buffers
** Would catch: a table entry admitting keys shorter than what setkey reads
**            (an out-of-bounds read on a short key); a setkey that merges
**            the new key into the old state or leaves a word of the old
**            key; a context that keeps the caller's key pointer (ASan
**            use-after-free, or a mismatch after the wipe); a write through
**            the const key; a context write past cra_ctxsize
** Artifact risk: none known.  (3) and (4) compare the kernel with itself
**            across histories, so they need no model. */
#include "common.h"

static void test_setkey (hegel_testcase *tc)
{
  int     which = hegel_draw_int (tc, 0, TT_NALGS - 1);
  size_t  lead  = (size_t) hegel_draw_int (tc, 0, 7);
  uint8_t key1[TT_KEY], key2[TT_KEY], block_e[TT_BLOCK], block_d[TT_BLOCK];
  uint8_t out_a[TT_BLOCK], out_b[TT_BLOCK];

  tt_draw_key (tc, key1);
  tt_draw_key (tc, key2);
  tt_draw_block (tc, block_e);
  tt_draw_block (tc, block_d);

  hegel_note (tc, tt_names[which]);
  tt_note_hex (tc, "first key", key1, TT_KEY);
  tt_note_hex (tc, "second key", key2, TT_KEY);
  tt_note_hex (tc, "block to encrypt", block_e, TT_BLOCK);
  tt_note_hex (tc, "block to decrypt", block_d, TT_BLOCK);

  struct crypto_alg *alg = tt_alg_checked (which);

  /* (1) tea_setkey / xtea_setkey read in_key[0..15] whatever key_len is, so
  ** the only thing keeping a shorter key out is this pair of bounds. */
  HEGEL_ASSERT_EQ (alg->cra_u.cipher.cia_min_keysize, TT_KEY,
                   "%s: cia_min_keysize, but setkey reads 16 key bytes", tt_names[which]);
  HEGEL_ASSERT_EQ (alg->cra_u.cipher.cia_max_keysize, TT_KEY,
                   "%s: cia_max_keysize, but setkey keeps 16 key bytes", tt_names[which]);

  /* Transform A: k1, then k2.  Each key in its own exact-size heap block,
  ** wiped and freed as soon as setkey returns. */
  struct crypto_tfm *tfm_a = tt_tfm_new (alg);
  uint8_t           *k;

  k = tt_exact (key1, TT_KEY, lead);
  HEGEL_ASSERT_EQ (tt_setkey (tfm_a, k), 0, "%s: first setkey", tt_names[which]);
  HEGEL_ASSERT_BYTES_EQ (k, key1, TT_KEY, "setkey wrote to the key it was given");
  memset (k, 0xEE, TT_KEY);
  tt_exact_free (k, lead);

  k = tt_exact (key2, TT_KEY, lead);
  HEGEL_ASSERT_EQ (tt_setkey (tfm_a, k), 0, "%s: second setkey", tt_names[which]);
  HEGEL_ASSERT_BYTES_EQ (k, key2, TT_KEY, "setkey wrote to the key it was given");
  memset (k, 0xEE, TT_KEY);
  tt_exact_free (k, lead);

  /* Transform B: k2 only, its key buffer alive and intact until the end. */
  struct crypto_tfm *tfm_b = tt_tfm_new (alg);
  uint8_t           *k_b   = tt_exact (key2, TT_KEY, 0);

  HEGEL_ASSERT_EQ (tt_setkey (tfm_b, k_b), 0, "%s: setkey on a fresh transform",
                   tt_names[which]);

  /* (3), (4): A and B are the same cipher under the same key. */
  tt_encrypt (tfm_a, out_a, block_e);
  tt_encrypt (tfm_b, out_b, block_e);
  HEGEL_ASSERT_BYTES_EQ (out_a, out_b, TT_BLOCK,
                         "%s encrypt: re-keyed transform != fresh transform, same key",
                         tt_names[which]);

  tt_decrypt (tfm_a, out_a, block_d);
  tt_decrypt (tfm_b, out_b, block_d);
  HEGEL_ASSERT_BYTES_EQ (out_a, out_b, TT_BLOCK,
                         "%s decrypt: re-keyed transform != fresh transform, same key",
                         tt_names[which]);

  tt_exact_free (k_b, 0);
  tt_tfm_free (tfm_b);
  tt_tfm_free (tfm_a);
}

int main (void)
{
  tt_module_init ();
  hegel_run_test_n (test_setkey, 2000);
  return tt_module_exit ();
}
