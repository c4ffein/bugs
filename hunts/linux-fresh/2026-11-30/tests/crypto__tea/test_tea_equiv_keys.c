/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    crypto/tea.c  tea_setkey(), tea_encrypt(), tea_decrypt()
**            (the "tea" entry of tea_algs[])
** Property:  TEA's equivalent keys.  With the key as four 32-bit words
**            K0..K3, flipping the top bit of K0 and K1 together, of K2 and
**            K3 together, or of all four, leaves the cipher unchanged:
**            E_K (b) == E_K' (b) and D_K (b) == D_K' (b) for every block b.
**            In the kernel's key layout (words stored low byte first) the
**            top bits are bit 7 of key bytes 3, 7, 11 and 15.
** Contract:  an algebraic identity of TEA as published, so of anything
**            that is TEA (tea.c:5-8; "tea" is what users ask for).  In one
**            half-round the two key words enter as
**            ((z << 4) + Ka) ^ (z + sum) ^ ((z >> 5) + Kb); adding 2^31 to
**            a 32-bit sum flips only its top bit, so flipping the top bits
**            of Ka and Kb flips the top bit of two XORed terms and cancels.
**            This is the "potential key weakness in the TEA algorithm"
**            that XTEA exists to address (crypto/Kconfig:559-561; Kelsey,
**            Schneier, Wagner, CRYPTO '96).
** Inputs:    key: 4 words, block: 2 words (edge values half the time),
**            direction, which pair(s) to flip (1..3)
** Would catch: key words paired with the wrong half-round or the wrong
**            term (K0 with K2, say); a key loaded in another byte order
**            (the top bits would sit in bytes 0, 4, 8, 12); a key word
**            combined by anything but 32-bit addition inside the XOR.
**            Independent of the model in common.h: no oracle but TEA's own
**            algebra, the kernel compared with itself under two keys.
** Artifact risk: none known.  The identity is exact, for every key and
**            block; nothing here is probabilistic.  The converse for XTEA
**            and XETA (such keys must NOT be equivalent) is deliberately
**            not asserted: it holds for almost every block, not for
**            every block. */
#include "common.h"

static void test_equivalent_keys (hegel_testcase *tc)
{
  int     flip = hegel_draw_int (tc, 1, 3);    /* bit 0: K0 and K1; bit 1: K2 and K3 */
  bool    enc  = hegel_draw_bool (tc);
  uint8_t key[TT_KEY], twin[TT_KEY], block[TT_BLOCK];
  uint8_t out_key[TT_BLOCK], out_twin[TT_BLOCK];

  tt_draw_key (tc, key);
  tt_draw_block (tc, block);

  memcpy (twin, key, TT_KEY);
  if (flip & 1) {
    twin[3] ^= 0x80;
    twin[7] ^= 0x80;
  }
  if (flip & 2) {
    twin[11] ^= 0x80;
    twin[15] ^= 0x80;
  }

  hegel_note (tc, enc ? "tea encrypt" : "tea decrypt");
  tt_note_hex (tc, "key", key, TT_KEY);
  tt_note_hex (tc, "equivalent key", twin, TT_KEY);
  tt_note_hex (tc, "block", block, TT_BLOCK);

  struct crypto_alg *alg      = tt_alg_checked (TT_TEA);
  struct crypto_tfm *tfm_key  = tt_tfm_new (alg);
  struct crypto_tfm *tfm_twin = tt_tfm_new (alg);
  uint8_t           *k_key    = tt_exact (key, TT_KEY, 0);
  uint8_t           *k_twin   = tt_exact (twin, TT_KEY, 0);

  HEGEL_ASSERT_EQ (tt_setkey (tfm_key, k_key), 0, "tea: setkey of a 16-byte key");
  HEGEL_ASSERT_EQ (tt_setkey (tfm_twin, k_twin), 0, "tea: setkey of a 16-byte key");

  tt_crypt (tfm_key, enc, out_key, block);
  tt_crypt (tfm_twin, enc, out_twin, block);
  HEGEL_ASSERT_BYTES_EQ (out_key, out_twin, TT_BLOCK,
                         "tea %s: two equivalent keys (flip mask %d) gave different blocks",
                         enc ? "encrypt" : "decrypt", flip);

  tt_exact_free (k_twin, 0);
  tt_exact_free (k_key, 0);
  tt_tfm_free (tfm_twin);
  tt_tfm_free (tfm_key);
}

int main (void)
{
  tt_module_init ();
  hegel_run_test_n (test_equivalent_keys, 2000);
  return tt_module_exit ();
}
