/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    crypto/tea.c  tea_encrypt(), tea_decrypt(), xtea_encrypt(),
**            xtea_decrypt(), xeta_encrypt(), xeta_decrypt() (and the two
**            setkeys), reached through the registered tea_algs[] entries
** Property:  for each of "tea", "xtea", "xeta", each direction, every key
**            and block, the kernel's output equals an independent model of
**            the published algorithm (common.h, "The model").  Before the
**            run, main() checks kernel and model against the published
**            all-zero vectors of TEA and XTEA.
** Contract:  tea.c:5-12 and crypto/Kconfig:553-564: "tea" is TEA, "xtea" is
**            XTEA, "xeta" is XTEA with the update evaluated "in the wrong
**            order", kept for compatibility: each must produce the bytes
**            other implementations of that name produce.  The byte layout
**            (words stored low byte first) is the one of the kernel's own
**            vectors, whose first TEA and XTEA entries are the published
**            zero vectors in that layout.
** Inputs:    alg 0..2, direction, key: 4 words, block: 2 words, each word an
**            edge value half the time (0, 1, 2^31 +- 1, 2^32 - 1, delta,
**            -delta, ...), any 32-bit value otherwise
** Would catch: a wrong cycle count or stop condition (tea.c:72, :133, :153),
**            delta or the starting sum (tea.c:96, :127, :151), a key word
**            used in the wrong half-round or picked with the wrong index
**            expression (sum & 3 against sum >> 11 & 3), a shift amount, a
**            byte-order slip in a load or store, an operator-precedence
**            slip in the one-line updates, and a tea_algs[] entry wired to
**            another cipher's function (tea.c:213-215, :226-228, :239-241)
** Artifact risk: the model is the oracle.  It shares no loop with tea.c
**            (cycle counter instead of a running sum and sentinel, 64-bit
**            arithmetic, byte-at-a-time I/O, one mixing function for both
**            directions) and main() pins it to the two published vectors:
**            exit 3 means the MODEL fails a published vector, a test
**            defect and not a kernel finding.  For XETA there is no
**            published vector: its model is the description at tea.c:10-12
**            (the XTEA line with ^ taken before +) and nothing more
**            independent exists, so an XETA-only red needs a second look
**            at tt_model_mix before it is reported. */
#include "common.h"

/* The published all-zero vectors: 128-bit key 0, block 0.
**   TEA:  41ea3a0a 94baa940   (two 32-bit words)
**   XTEA: dee9d4d8 f7131ed9
** Each word stored low byte first, the kernel's layout.  XETA has none. */
static const uint8_t zero_vector_tea[TT_BLOCK] =
  { 0x0a, 0x3a, 0xea, 0x41, 0x40, 0xa9, 0xba, 0x94 };
static const uint8_t zero_vector_xtea[TT_BLOCK] =
  { 0xd8, 0xd4, 0xe9, 0xde, 0xd9, 0x1e, 0x13, 0xf7 };

/* 0 = kernel and model both give the published vector, in both directions;
** 3 = the model does not (test defect); 1 = the kernel does not. */
static int check_zero_vector (int which, const uint8_t *expect)
{
  static const uint8_t zero[TT_KEY];    /* TT_KEY >= TT_BLOCK: also the zero block */
  uint8_t              got[TT_BLOCK];
  struct crypto_alg   *alg = tt_alg (which);
  struct crypto_tfm   *tfm;
  int                  rc = 0;

  if (alg == NULL) {
    fprintf (stderr, "%s: not registered\n", tt_names[which]);
    return 1;
  }

  tt_model_crypt (which, true, zero, zero, got);
  if (memcmp (got, expect, TT_BLOCK) != 0)
    rc = 3;
  tt_model_crypt (which, false, zero, expect, got);
  if (memcmp (got, zero, TT_BLOCK) != 0)
    rc = 3;
  if (rc != 0) {
    fprintf (stderr, "%s: the test's MODEL fails the published zero vector (test defect)\n",
             tt_names[which]);
    return rc;
  }

  tfm = calloc (1, sizeof (struct crypto_tfm) + alg->cra_ctxsize);
  if (tfm == NULL) {
    fprintf (stderr, "out of memory\n");
    return 2;
  }
  tfm->__crt_alg = alg;
  if (tt_setkey (tfm, zero) != 0)
    rc = 1;
  tt_encrypt (tfm, got, zero);
  if (memcmp (got, expect, TT_BLOCK) != 0)
    rc = 1;
  tt_decrypt (tfm, got, expect);
  if (memcmp (got, zero, TT_BLOCK) != 0)
    rc = 1;
  free (tfm);
  if (rc != 0)
    fprintf (stderr, "%s: crypto/tea.c fails the published zero vector\n", tt_names[which]);
  return rc;
}

static void test_model (hegel_testcase *tc)
{
  int     which = hegel_draw_int (tc, 0, TT_NALGS - 1);
  bool    enc   = hegel_draw_bool (tc);
  uint8_t key[TT_KEY], block[TT_BLOCK], want[TT_BLOCK];

  tt_draw_key (tc, key);
  tt_draw_block (tc, block);

  hegel_note (tc, tt_names[which]);
  hegel_note (tc, enc ? "encrypt" : "decrypt");
  tt_note_hex (tc, "key", key, TT_KEY);
  tt_note_hex (tc, "block", block, TT_BLOCK);

  struct crypto_alg *alg = tt_alg_checked (which);
  struct crypto_tfm *tfm = tt_tfm_new (alg);
  uint8_t           *k   = tt_exact (key, TT_KEY, 0);
  uint8_t           *src = tt_exact (block, TT_BLOCK, 0);
  uint8_t           *dst = tt_exact (NULL, TT_BLOCK, 0);

  HEGEL_ASSERT_EQ (tt_setkey (tfm, k), 0, "%s: setkey of a 16-byte key", tt_names[which]);
  tt_crypt (tfm, enc, dst, src);

  tt_model_crypt (which, enc, key, block, want);
  tt_note_hex (tc, "kernel", dst, TT_BLOCK);
  tt_note_hex (tc, "model", want, TT_BLOCK);
  HEGEL_ASSERT_BYTES_EQ (dst, want, TT_BLOCK, "%s %s: kernel output != model output",
                         tt_names[which], enc ? "encrypt" : "decrypt");

  tt_exact_free (dst, 0);
  tt_exact_free (src, 0);
  tt_exact_free (k, 0);
  tt_tfm_free (tfm);
}

int main (void)
{
  int rc;

  tt_module_init ();

  rc = check_zero_vector (TT_TEA, zero_vector_tea);
  if (rc == 0)
    rc = check_zero_vector (TT_XTEA, zero_vector_xtea);
  if (rc != 0)
    return rc;

  hegel_run_test_n (test_model, 3000);
  return tt_module_exit ();
}
