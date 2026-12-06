/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    crypto/cmac.c  cmac_create(), cmac_init_tfm(),
**            crypto_cmac_digest_setkey(), _init(), _update(), _finup(),
**            cmac_exit_tfm()
** Property:  for every key, message and legal sequence of ->update calls,
**            the digest the template computes equals CMAC(K, M) as NIST
**            SP 800-38B section 6.2 defines it, computed by a byte-wise
**            model that sees the whole message at once.
** Contract:  SP 800-38B sections 6.1-6.2 (cmac.c:3 "CMAC: Cipher Block Mode
**            for Authentication"); the calls an algorithm flagged
**            BLOCK_ONLY | FINAL_NONZERO (cmac.c:200-201) receives are those
**            of crypto/shash.c:142-172, which common.h's driver reproduces;
**            callers hash in one piece (crypto/krb5/rfc6803_camellia.c:162-166)
**            and in many (crypto/testmgr.c's chunked hash tests).
** Inputs:    block size 8 or 16; key 1..32 bytes, any bytes; message 0..~10
**            blocks, half of the time exactly on, one under or one over a
**            block boundary; each ->update length drawn from bs..remaining-1;
**            optionally another key set first.
** Would catch: the padded/complete decision off by one at len == bs or at a
**            multiple of bs (K1 used for K2 or the reverse); 0x80 placed at
**            the wrong offset; the empty message mishandled; a block dropped,
**            repeated or chained out of order when ->update gets several
**            blocks or a non-multiple length; ->update returning the wrong
**            remainder; ->init clearing less than the chaining value; a key
**            or key length not passed whole to the child; a read past the
**            data or a write past the desc / tfm context (ASan: every buffer
**            is a heap block of the exact size).
** Artifact risk: the driver is our reading of crypto/shash.c, not that file
**            (it cannot be compiled here: it pulls crypto/internal.h); the
**            child is the toy function of common.h, not a real cipher, which
**            is all CMAC needs since it only ever calls encrypt.  The model
**            keys a cipher object of its own. */

#include "common.h"

static void test_vs_model (hegel_testcase *tc)
{
  struct cmac_env e;
  unsigned int    bs     = hegel_draw_bool (tc) ? 16 : 8;
  unsigned int    keylen = (unsigned int) hegel_draw_int (tc, 1, 32);
  u8             *key    = h_draw_buf (tc, keylen);
  size_t          len    = h_draw_len (tc, bs, 10);
  u8             *msg    = h_draw_buf (tc, len);
  int             rekey  = hegel_draw_bool (tc);
  u8              got[16], want[16];
  char            note[96];
  int             err;

  snprintf (note, sizeof note, "bs=%u keylen=%u len=%zu rekey=%d", bs, keylen, len, rekey);
  hegel_note (tc, note);

  h_env_open (&e, bs, toy_setkey, toy_encrypt);
  HEGEL_ASSERT_EQ (e.alg->digestsize, bs, "a CMAC tag is one cipher block");

  if (rekey) {
    unsigned int oldlen = (unsigned int) hegel_draw_int (tc, 1, 32);
    u8          *old    = h_draw_buf (tc, oldlen);

    err = e.alg->setkey (e.tfm, old, oldlen);
    HEGEL_ASSERT (err == 0, "first setkey returned %d", err);
  }
  err = e.alg->setkey (e.tfm, key, keylen);
  HEGEL_ASSERT (err == 0, "setkey returned %d", err);

  h_digest (&e, tc, msg, len, got);

  err = m_cmac (toy_setkey, toy_encrypt, bs, key, keylen, msg, len, want);
  if (err)
    hegel_health_fail ("the model could not key its cipher");

  HEGEL_ASSERT_BYTES_EQ (got, want, bs, "bs=%u keylen=%u len=%zu", bs, keylen, len);

  h_env_close (&e);
  HEGEL_ASSERT_EQ (hk.ciphers_live, 0, "child tfm not released by exit_tfm");
  HEGEL_ASSERT_EQ (hk_slab.live, 0, "allocations left after the instance was freed");
}

int main (void)
{
  hegel_run_test_n (test_vs_model, 3000);
  return 0;
}
