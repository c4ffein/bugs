/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Differential with the software RSA (crypto/rsa.c): a well-formed private key that
** the software implementation accepted (crypto_akcipher_set_priv_key on the fallback
** tfm returned 0) must be usable through hpre_rsa_setprivkey too, either on the
** hardware or by falling back.  Keys here have a supported modulus size but
** unbalanced primes (|p| > |n|/2, |q| = |n| - |p|), which RSA allows and the software
** path handles; hpre_rsa_setkey_crt rejects any CRT field longer than key_sz/2 with
** -EINVAL instead of falling back (hpre_crt_para_get). */
#include "hpre_harness.h"
#include "hpre_rsa_gen.h"

static void
test_rsa_unbalanced (hegel_testcase *tc)
{
  struct crypto_akcipher *tfm = rsa_tfm_new (tc);
  rsa_case k;
  rsa_case_draw (tc, &k, true, true);
  stub_soft_akc_setkey_ret = 0;          /* the software RSA accepted the key */
  int ret = hpre_rsa_setprivkey (tfm, "ber", 3);
  HEGEL_ASSERT (ret == 0, "software-accepted unbalanced key (n %d bytes, p %zu, q %zu) "
                "rejected with %d", k.key_sz, k.val_len[F_P], k.val_len[F_Q], ret);
  hpre_rsa_exit_tfm (tfm);
}

int
main (void)
{
  hegel_run_test_n (test_rsa_unbalanced, 300);
  return 0;
}
