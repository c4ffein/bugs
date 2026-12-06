/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Robustness of the DH set_secret path: hpre_dh_set_secret(tfm, buf, len) on an
** arbitrary packed secret must never read outside buf[0, len) (ASan: buf is
** malloc'd to exactly len bytes) and must return 0 or a negative errno.
** The bytes go through the real crypto_dh_decode_key (crypto/dh_helper.c) first;
** the header fields (secret.len, key/p/g sizes) are drawn independently of len,
** including size triples whose sum wraps unsigned int.
** Suspect (crypto/dh_helper.c, __crypto_dh_decode_key): it checks secret.len against
** the sizes but never against len (crypto/ecdh_helper.c does: "len < secret.len"),
** and crypto_dh_key_len sums three u32 sizes without overflow checks. */
#include "hpre_harness.h"

static void
test_dh_secret_robust (hegel_testcase *tc)
{
  struct crypto_kpp *tfm = hegel_alloc (tc, sizeof *tfm);
  tfm->ctx = hegel_alloc (tc, sizeof (struct hpre_ctx));
  tfm->alg_name = "dh";
  if (hpre_dh_init_tfm (tfm))
    hegel_health_fail ("hpre_dh_init_tfm failed");

  unsigned int ks, ps, gs;
  switch (HEGEL_DRAW_INT (0, 3)) {
  case 0:                                  /* small */
    ps = (unsigned int) HEGEL_DRAW_INT (0, 128);
    ks = (unsigned int) HEGEL_DRAW_INT (0, ps);
    gs = (unsigned int) HEGEL_DRAW_INT (0, ps);
    break;
  case 1:                                  /* hardware sizes */
    ps = HEGEL_DRAW_BOOL () ? 96 : 128;
    ks = (unsigned int) HEGEL_DRAW_INT (0, ps);
    gs = (unsigned int) HEGEL_DRAW_INT (0, ps);
    break;
  case 2: {                                /* sum wraps 2^32 to a small value */
    ps = 0x80000000u + (unsigned int) HEGEL_DRAW_INT (0, 64);
    ks = ps;
    unsigned int small = (unsigned int) HEGEL_DRAW_INT (0, 200);
    gs = (unsigned int) (small - (ks + ps));
    break;
  }
  default:
    ks = (unsigned int) HEGEL_DRAW_U64 (0, UINT32_MAX);
    ps = (unsigned int) HEGEL_DRAW_U64 (0, UINT32_MAX);
    gs = (unsigned int) HEGEL_DRAW_U64 (0, UINT32_MAX);
    break;
  }
  unsigned int minsz = (unsigned int) (sizeof (struct kpp_secret) + 3 * sizeof (int));
  unsigned int claimed = minsz + ks + ps + gs;          /* what the decoder will expect */
  unsigned short slen = HEGEL_DRAW_INT (0, 3) ? (unsigned short) claimed
                                              : (unsigned short) HEGEL_DRAW_INT (0, 65535);
  /* actual buffer: the claimed length, shorter, or anything up to 1 KB */
  unsigned int len;
  switch (HEGEL_DRAW_INT (0, 2)) {
  case 0:  len = slen; break;
  case 1:  len = (unsigned int) HEGEL_DRAW_INT (0, slen); break;
  default: len = (unsigned int) HEGEL_DRAW_INT (0, 1024); break;
  }
  if (len > 70000)
    len = 70000;

  u8 *buf = malloc (len ? len : 1);
  u8 *p = buf;
  hegel_draw_bytes (tc, len, len, buf, len ? (int) len : 1);
  struct kpp_secret sec = { .type = CRYPTO_KPP_SECRET_TYPE_DH, .len = slen };
  if (HEGEL_DRAW_INT (0, 7) == 0)
    sec.type = (unsigned short) HEGEL_DRAW_INT (0, 3);
  u8 hdr[sizeof (struct kpp_secret) + 3 * sizeof (unsigned int)];
  memcpy (hdr, &sec, sizeof sec);
  memcpy (hdr + sizeof sec, &ks, 4);
  memcpy (hdr + sizeof sec + 4, &ps, 4);
  memcpy (hdr + sizeof sec + 8, &gs, 4);
  memcpy (p, hdr, len < sizeof hdr ? len : sizeof hdr);
  if (len > sizeof hdr)
    p[sizeof hdr + (ks < len - sizeof hdr ? ks : 0)] |= 1;   /* make p likely non-zero */

  char msg[160];
  snprintf (msg, sizeof msg, "len=%u secret.len=%u type=%u key=%#x p=%#x g=%#x (sum+min=%#x)",
            len, slen, sec.type, ks, ps, gs, claimed);
  hegel_note (tc, msg);

  int ret = hpre_dh_set_secret (tfm, buf, len);
  HEGEL_ASSERT (ret <= 0, "returned %d", ret);
  hpre_dh_exit_tfm (tfm);
  free (buf);
}

int
main (void)
{
  hegel_run_test_n (test_dh_secret_robust, 2000);
  return 0;
}
