/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    crypto/tea.c  the six encrypt / decrypt functions and the two
**            setkeys, reached through the registered tea_algs[] entries
** Property:  the result of one block operation depends only on (key bytes,
**            block bytes), not on where the buffers are:
**              (a) key, src and dst at any byte offset, each ending exactly
**                  at the end of its heap block, give the same 8 output
**                  bytes as aligned buffers do;
**              (b) dst == src (in place) gives those same bytes;
**              (c) src is not written when dst != src, and nothing is
**                  written before dst (the bytes after it are ASan's).
** Contract:  include/linux/crypto.h:226-234: the buffers are "at least of
**            @cra_blocksize size" and aligned to @cra_alignmask, which
**            tea.c leaves at 0, so crypto/cipher.c:66-76 passes the
**            caller's pointers straight through at any alignment
**            (crypto.h:279-286: the alignmask is what the implementation
**            "requires for input and output buffers").  In-place calls are
**            what the kernel does: crypto/testmgr.c:2774-2778,
**            crypto/cmac.c:110, crypto/ccm.c:800, crypto/essiv.c:147,
**            crypto/cipher.c:72.  src is `const u8 *` (crypto.h:256-257).
** Inputs:    alg 0..2, direction, key and block as in the other tests,
**            three byte offsets 0..7 (key, src, dst)
** Would catch: an output word stored before the second input word is
**            loaded (wrong only in place); a load or store wider than the
**            8-byte block or the 16-byte key (ASan: every buffer ends at
**            its heap block's end); a store through src; a context
**            larger than cra_ctxsize (the transform is allocated exactly)
** Artifact risk: none known.  (a) cannot fail on alignment alone on x86,
**            where unaligned loads are legal and the alignment sanitizer is
**            off: its teeth are the ASan-guarded buffer ends. */
#include "common.h"

static void test_buffers (hegel_testcase *tc)
{
  int     which    = hegel_draw_int (tc, 0, TT_NALGS - 1);
  bool    enc      = hegel_draw_bool (tc);
  size_t  lead_key = (size_t) hegel_draw_int (tc, 0, 7);
  size_t  lead_src = (size_t) hegel_draw_int (tc, 0, 7);
  size_t  lead_dst = (size_t) hegel_draw_int (tc, 0, 7);
  uint8_t key[TT_KEY], block[TT_BLOCK], ref[TT_BLOCK];
  char    shape[96];

  tt_draw_key (tc, key);
  tt_draw_block (tc, block);

  snprintf (shape, sizeof shape, "%s %s, offsets: key %zu, src %zu, dst %zu", tt_names[which],
            enc ? "encrypt" : "decrypt", lead_key, lead_src, lead_dst);
  hegel_note (tc, shape);
  tt_note_hex (tc, "key", key, TT_KEY);
  tt_note_hex (tc, "block", block, TT_BLOCK);

  struct crypto_alg *alg = tt_alg_checked (which);

  /* The reference: aligned key, aligned and distinct src and dst. */
  {
    struct crypto_tfm *tfm = tt_tfm_new (alg);
    uint8_t           *k   = tt_exact (key, TT_KEY, 0);
    uint8_t           *src = tt_exact (block, TT_BLOCK, 0);
    uint8_t           *dst = tt_exact (NULL, TT_BLOCK, 0);

    HEGEL_ASSERT_EQ (tt_setkey (tfm, k), 0, "%s: setkey of a 16-byte key", tt_names[which]);
    tt_crypt (tfm, enc, dst, src);
    memcpy (ref, dst, TT_BLOCK);

    tt_exact_free (dst, 0);
    tt_exact_free (src, 0);
    tt_exact_free (k, 0);
    tt_tfm_free (tfm);
  }

  /* (a) and (c): the same operation with the three buffers at byte offsets,
  ** and (b): in place.  One transform, keyed from the offset key. */
  {
    struct crypto_tfm *tfm = tt_tfm_new (alg);
    uint8_t           *k   = tt_exact (key, TT_KEY, lead_key);
    uint8_t           *src = tt_exact (block, TT_BLOCK, lead_src);
    uint8_t           *dst = tt_exact (NULL, TT_BLOCK, lead_dst);
    uint8_t           *buf = tt_exact (block, TT_BLOCK, lead_dst);

    HEGEL_ASSERT_EQ (tt_setkey (tfm, k), 0, "%s: setkey of a 16-byte key", tt_names[which]);

    tt_crypt (tfm, enc, dst, src);
    HEGEL_ASSERT_BYTES_EQ (dst, ref, TT_BLOCK,
                           "the output changed with the position of key, src or dst");
    HEGEL_ASSERT_BYTES_EQ (src, block, TT_BLOCK, "src was written to");
    for (size_t i = 0; i < lead_src; i++)
      HEGEL_ASSERT_EQ (src[-(ptrdiff_t) lead_src + (ptrdiff_t) i], 0xA5,
                       "byte %zu before src was written to", lead_src - i);
    for (size_t i = 0; i < lead_dst; i++)
      HEGEL_ASSERT_EQ (dst[-(ptrdiff_t) lead_dst + (ptrdiff_t) i], 0xA5,
                       "byte %zu before dst was written to", lead_dst - i);

    tt_crypt (tfm, enc, buf, buf);
    HEGEL_ASSERT_BYTES_EQ (buf, ref, TT_BLOCK, "in place (dst == src) != out of place");
    for (size_t i = 0; i < lead_dst; i++)
      HEGEL_ASSERT_EQ (buf[-(ptrdiff_t) lead_dst + (ptrdiff_t) i], 0xA5,
                       "in place: byte %zu before the block was written to", lead_dst - i);

    tt_exact_free (buf, lead_dst);
    tt_exact_free (dst, lead_dst);
    tt_exact_free (src, lead_src);
    tt_exact_free (k, lead_key);
    tt_tfm_free (tfm);
  }
}

int main (void)
{
  tt_module_init ();
  hegel_run_test_n (test_buffers, 2000);
  return tt_module_exit ();
}
