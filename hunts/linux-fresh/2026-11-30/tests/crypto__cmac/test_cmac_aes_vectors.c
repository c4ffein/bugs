/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    crypto/cmac.c  crypto_cmac_digest_setkey(), _init(), _update(),
**            _finup(), on a real AES child
** Property:  cmac(aes) of the NIST SP 800-38B / RFC 4493 example messages
**            equals the published tag, whichever legal sequence of ->update
**            calls delivers the message; and for the AES-128 key the stored
**            subkeys are RFC 4493's K1 and K2.
** Contract:  RFC 4493 section 4 (AES-128: subkeys and Examples 1-4, lengths
**            0, 16, 40, 64) and SP 800-38B Appendix D (AES-256, lengths 0
**            and 64): the same vectors crypto/testmgr.h:7004-7071 binds
**            "cmac(aes)" to.  The call sequences are those of
**            crypto/shash.c:142-172 (see common.h).
** Inputs:    one of the six vectors; each ->update length drawn from
**            16..remaining-1 (so the 40- and 64-byte messages arrive as one,
**            two or three updates of 16..63 bytes before the final block).
** Would catch: any deviation from the standard that the model of
**            test_cmac_vs_model.c could share with cmac.c by misreading the
**            same text (bit order of the doubling, the constant 0x87, which
**            subkey goes with a complete block, where the 0x80 goes), and a
**            chunking-dependent result on the standard's own messages.
** Artifact risk: the child is aes_ref.h, our textbook AES, not the kernel's;
**            it is checked against FIPS 197 Appendix C first and the model
**            against the published tags, and either mismatch is reported as
**            a health failure (the test is wrong), never as a kernel bug. */

#include "common.h"
#include "aes_ref.h"

static const u8 key128[16] = {
  0x2b, 0x7e, 0x15, 0x16, 0x28, 0xae, 0xd2, 0xa6,
  0xab, 0xf7, 0x15, 0x88, 0x09, 0xcf, 0x4f, 0x3c
};
static const u8 key256[32] = {
  0x60, 0x3d, 0xeb, 0x10, 0x15, 0xca, 0x71, 0xbe,
  0x2b, 0x73, 0xae, 0xf0, 0x85, 0x7d, 0x77, 0x81,
  0x1f, 0x35, 0x2c, 0x07, 0x3b, 0x61, 0x08, 0xd7,
  0x2d, 0x98, 0x10, 0xa3, 0x09, 0x14, 0xdf, 0xf4
};
/* The 64-byte message of the examples; shorter ones are its prefixes. */
static const u8 text64[64] = {
  0x6b, 0xc1, 0xbe, 0xe2, 0x2e, 0x40, 0x9f, 0x96,
  0xe9, 0x3d, 0x7e, 0x11, 0x73, 0x93, 0x17, 0x2a,
  0xae, 0x2d, 0x8a, 0x57, 0x1e, 0x03, 0xac, 0x9c,
  0x9e, 0xb7, 0x6f, 0xac, 0x45, 0xaf, 0x8e, 0x51,
  0x30, 0xc8, 0x1c, 0x46, 0xa3, 0x5c, 0xe4, 0x11,
  0xe5, 0xfb, 0xc1, 0x19, 0x1a, 0x0a, 0x52, 0xef,
  0xf6, 0x9f, 0x24, 0x45, 0xdf, 0x4f, 0x9b, 0x17,
  0xad, 0x2b, 0x41, 0x7b, 0xe6, 0x6c, 0x37, 0x10
};
/* RFC 4493 section 4, "Subkey Generation" */
static const u8 rfc_K1[16] = {
  0xfb, 0xee, 0xd6, 0x18, 0x35, 0x71, 0x33, 0x66,
  0x7c, 0x85, 0xe0, 0x8f, 0x72, 0x36, 0xa8, 0xde
};
static const u8 rfc_K2[16] = {
  0xf7, 0xdd, 0xac, 0x30, 0x6a, 0xe2, 0x66, 0xcc,
  0xf9, 0x0b, 0xc1, 0x1e, 0xe4, 0x6d, 0x51, 0x3b
};

struct vector {
  const u8    *key;
  unsigned int keylen;
  size_t       len;             /* prefix of text64 */
  u8           tag[16];
};

static const struct vector vectors[] = {
  { key128, 16, 0,
    { 0xbb, 0x1d, 0x69, 0x29, 0xe9, 0x59, 0x37, 0x28,
      0x7f, 0xa3, 0x7d, 0x12, 0x9b, 0x75, 0x67, 0x46 } },
  { key128, 16, 16,
    { 0x07, 0x0a, 0x16, 0xb4, 0x6b, 0x4d, 0x41, 0x44,
      0xf7, 0x9b, 0xdd, 0x9d, 0xd0, 0x4a, 0x28, 0x7c } },
  { key128, 16, 40,
    { 0xdf, 0xa6, 0x67, 0x47, 0xde, 0x9a, 0xe6, 0x30,
      0x30, 0xca, 0x32, 0x61, 0x14, 0x97, 0xc8, 0x27 } },
  { key128, 16, 64,
    { 0x51, 0xf0, 0xbe, 0xbf, 0x7e, 0x3b, 0x9d, 0x92,
      0xfc, 0x49, 0x74, 0x17, 0x79, 0x36, 0x3c, 0xfe } },
  { key256, 32, 0,
    { 0x02, 0x89, 0x62, 0xf6, 0x1b, 0x7b, 0xf8, 0x9e,
      0xfc, 0x6b, 0x55, 0x1f, 0x46, 0x67, 0xd9, 0x83 } },
  { key256, 32, 64,
    { 0xe1, 0x99, 0x21, 0x90, 0x54, 0x9f, 0x6e, 0xd5,
      0x69, 0x6a, 0x2c, 0x05, 0x6c, 0x31, 0x54, 0x10 } },
};
#define N_VECTORS ((int) (sizeof vectors / sizeof vectors[0]))

/* 1 when aes_ref.h is AES and the model reproduces every published tag. */
static int setup_is_sound (void)
{
  int i;

  if (!aes_ref_selfcheck ())
    return 0;
  for (i = 0; i < N_VECTORS; i++) {
    u8 mac[16];

    if (m_cmac (aes_ref_setkey, aes_ref_encrypt, 16, vectors[i].key, vectors[i].keylen,
                text64, vectors[i].len, mac) != 0)
      return 0;
    if (memcmp (mac, vectors[i].tag, 16) != 0)
      return 0;
  }
  return 1;
}

/* Computed once in main (), before the run forks its cases. */
static int setup_sound;

static void test_aes_vectors (hegel_testcase *tc)
{
  struct cmac_env      e;
  int                  vi = hegel_draw_int (tc, 0, N_VECTORS - 1);
  const struct vector *v  = &vectors[vi];
  u8                   got[16];
  char                 note[64];
  int                  err;

  if (!setup_sound)
    hegel_health_fail ("aes_ref.h fails FIPS 197 Appendix C, or the model fails the "
                       "published CMAC tags: fix the test, not the kernel");

  snprintf (note, sizeof note, "vector %d: keylen=%u len=%zu", vi, v->keylen, v->len);
  hegel_note (tc, note);

  h_env_open (&e, 16, aes_ref_setkey, aes_ref_encrypt);
  err = e.alg->setkey (e.tfm, v->key, v->keylen);
  HEGEL_ASSERT (err == 0, "setkey (keylen %u) returned %d", v->keylen, err);

  if (v->keylen == 16) {
    HEGEL_ASSERT_BYTES_EQ (h_subkey (&e, 1), rfc_K1, 16, "K1 of RFC 4493");
    HEGEL_ASSERT_BYTES_EQ (h_subkey (&e, 2), rfc_K2, 16, "K2 of RFC 4493");
  }

  h_digest (&e, tc, text64, v->len, got);
  HEGEL_ASSERT_BYTES_EQ (got, v->tag, 16, "vector %d (keylen %u, len %zu)",
                         vi, v->keylen, v->len);

  h_env_close (&e);
}

int main (void)
{
  setup_sound = setup_is_sound ();
  hegel_run_test_n (test_aes_vectors, 500);
  return 0;
}
