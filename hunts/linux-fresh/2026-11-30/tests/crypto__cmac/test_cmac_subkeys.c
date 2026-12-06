/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    crypto/cmac.c  crypto_cmac_digest_setkey()
** Property:  after setkey, the tfm context holds K1 = L*x and K2 = L*x^2 in
**            GF(2^b) (R_128 = 0x87, R_64 = 0x1B), K1 first, where
**            L = CIPH_K(0^b); whatever key the tfm had before.
** Contract:  NIST SP 800-38B section 6.1 (subkey generation); cmac.c:23-31
**            (the layout comment: "consts (block size * 2)") and
**            cmac.c:127-132 (finup picks consts + 0 for a complete last
**            block, consts + bs for a padded one).  Published anchors: RFC
**            4493 section 4 (AES-128: L, K1, K2) and the SP 800-38B TDEA
**            example whose subkeys are 9198e9d3 14e6535f / 2331d3a6 29cca6a5.
** Inputs:    block size 8 or 16; L chosen byte for byte (the child cipher
**            is E_K(x) = x ^ K, so L is the key): arbitrary, or all-zero /
**            all-ones with the top byte, the two bytes around the 64-bit
**            word boundary and the last byte set to edge values; optionally
**            a different key set first.
** Would catch: a lost carry between the two 64-bit halves of a 128-bit
**            block; the reduction applied on the wrong bit, with the wrong
**            constant for the block size, or to the wrong end; K1 and K2
**            stored in the wrong order or byte order; a rekey that leaves
**            part of the old subkeys behind.
** Artifact risk: the child is not a real cipher (shim/cmac_kapi.h hooks);
**            setkey only needs one block encryption from it, and the model
**            gets L from the same definition.  The model itself is checked
**            against the two published anchors first (a mismatch there is a
**            health failure: the test is wrong, not the kernel). */

#include "common.h"

/* RFC 4493 section 4: AES-128(2b7e1516 28aed2a6 abf71588 09cf4f3c, 0^128) */
static const u8 anchor16_L[16] = {
  0x7d, 0xf7, 0x6b, 0x0c, 0x1a, 0xb8, 0x99, 0xb3,
  0x3e, 0x42, 0xf0, 0x47, 0xb9, 0x1b, 0x54, 0x6f
};
static const u8 anchor16_K1[16] = {
  0xfb, 0xee, 0xd6, 0x18, 0x35, 0x71, 0x33, 0x66,
  0x7c, 0x85, 0xe0, 0x8f, 0x72, 0x36, 0xa8, 0xde
};
static const u8 anchor16_K2[16] = {
  0xf7, 0xdd, 0xac, 0x30, 0x6a, 0xe2, 0x66, 0xcc,
  0xf9, 0x0b, 0xc1, 0x1e, 0xe4, 0x6d, 0x51, 0x3b
};
/* SP 800-38B, three-key TDEA example: CIPH_K(0^64) and its subkeys */
static const u8 anchor8_L[8]  = { 0xc8, 0xcc, 0x74, 0xe9, 0x8a, 0x73, 0x29, 0xa2 };
static const u8 anchor8_K1[8] = { 0x91, 0x98, 0xe9, 0xd3, 0x14, 0xe6, 0x53, 0x5f };
static const u8 anchor8_K2[8] = { 0x23, 0x31, 0xd3, 0xa6, 0x29, 0xcc, 0xa6, 0xa5 };

static const u8 edge_bytes[] = { 0x00, 0x01, 0x3f, 0x40, 0x7f, 0x80, 0xbf, 0xc0, 0xfe, 0xff };
#define N_EDGE ((int) (sizeof edge_bytes / sizeof edge_bytes[0]))

static int model_matches_anchors (void)
{
  u8 k1[16], k2[16];

  m_subkeys (anchor16_L, 16, k1, k2);
  if (memcmp (k1, anchor16_K1, 16) != 0 || memcmp (k2, anchor16_K2, 16) != 0)
    return 0;
  m_subkeys (anchor8_L, 8, k1, k2);
  return memcmp (k1, anchor8_K1, 8) == 0 && memcmp (k2, anchor8_K2, 8) == 0;
}

static void test_subkeys (hegel_testcase *tc)
{
  struct cmac_env e;
  unsigned int    bs = hegel_draw_bool (tc) ? 16 : 8;
  int             kind = hegel_draw_int (tc, 0, 2);   /* 0 bytes, 1 edges, 2 anchor */
  u8              L[16] = { 0 };
  u8              want1[16], want2[16];
  char            hex[40], note[96];
  int             err;

  if (!model_matches_anchors ())
    hegel_health_fail ("the model's subkeys disagree with RFC 4493 / SP 800-38B: "
                       "fix m_double in common.h");

  if (kind == 0) {
    int got = hegel_draw_bytes (tc, (int) bs, (int) bs, L, (int) bs);

    if (got != (int) bs)
      hegel_health_fail ("hegel_draw_bytes returned a short buffer");
  } else if (kind == 1) {
    /* A flat background, then edge values where the carries are: the top
    ** byte (the reduction), both sides of the 64-bit word boundary of a
    ** 16-byte block (bytes bs/2 - 1 and bs/2), and the last byte (where
    ** R_b lands). */
    memset (L, hegel_draw_bool (tc) ? 0xff : 0x00, bs);
    L[0]          = edge_bytes[hegel_draw_int (tc, 0, N_EDGE - 1)];
    L[bs / 2 - 1] = edge_bytes[hegel_draw_int (tc, 0, N_EDGE - 1)];
    L[bs / 2]     = edge_bytes[hegel_draw_int (tc, 0, N_EDGE - 1)];
    L[bs - 1]     = edge_bytes[hegel_draw_int (tc, 0, N_EDGE - 1)];
  } else {
    memcpy (L, bs == 16 ? anchor16_L : anchor8_L, bs);
  }

  h_env_open (&e, bs, xor_setkey, xor_encrypt);

  if (hegel_draw_bool (tc)) {
    /* An earlier key: its subkeys must not survive the next setkey. */
    u8 old[16];
    int got = hegel_draw_bytes (tc, (int) bs, (int) bs, old, (int) bs);

    if (got != (int) bs)
      hegel_health_fail ("hegel_draw_bytes returned a short buffer");
    err = e.alg->setkey (e.tfm, old, bs);
    HEGEL_ASSERT (err == 0, "first setkey returned %d", err);
  }

  h_hex (hex, sizeof hex, L, bs);
  snprintf (note, sizeof note, "bs=%u L=%s", bs, hex);
  hegel_note (tc, note);

  err = e.alg->setkey (e.tfm, L, bs);
  HEGEL_ASSERT (err == 0, "setkey returned %d", err);

  if (kind == 2) {
    /* Published values, independent of the model. */
    memcpy (want1, bs == 16 ? anchor16_K1 : anchor8_K1, bs);
    memcpy (want2, bs == 16 ? anchor16_K2 : anchor8_K2, bs);
  } else {
    m_subkeys (L, bs, want1, want2);
  }

  HEGEL_ASSERT_BYTES_EQ (h_subkey (&e, 1), want1, bs, "K1, bs=%u, L=%s", bs, hex);
  HEGEL_ASSERT_BYTES_EQ (h_subkey (&e, 2), want2, bs, "K2, bs=%u, L=%s", bs, hex);

  h_env_close (&e);
  HEGEL_ASSERT_EQ (hk_slab.live, 0, "allocations left after the instance was freed");
}

int main (void)
{
  hegel_run_test_n (test_subkeys, 2000);
  return 0;
}
