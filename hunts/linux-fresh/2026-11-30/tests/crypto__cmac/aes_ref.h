/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* A textbook AES block encryption (FIPS 197), as a child cipher for the
** known-answer test: byte-oriented, S-box computed from the field inverse
** and the affine map, no tables copied from anywhere.  Slow, and only for
** tests.  aes_ref_selfcheck() compares it with FIPS 197 Appendix C before
** any test trusts it.  Include after common.h. */

#ifndef CMAC_AES_REF_H
#define CMAC_AES_REF_H

static u8  aes_ref_sbox[256];
static int aes_ref_ready;

static inline u8 aes_ref_xtime (u8 x)
{
  return (u8) (((unsigned int) x << 1) ^ ((x & 0x80) ? 0x11b : 0));
}

static u8 aes_ref_mul (u8 a, u8 b)
{
  u8 p = 0;

  while (b) {
    if (b & 1)
      p ^= a;
    a = aes_ref_xtime (a);
    b >>= 1;
  }
  return p;
}

static inline u8 aes_ref_rotl8 (u8 x, unsigned int n)
{
  return (u8) (((unsigned int) x << n) | ((unsigned int) x >> (8 - n)));
}

static void aes_ref_init (void)
{
  unsigned int x, y;

  if (aes_ref_ready)
    return;
  for (x = 0; x < 256; x++) {
    u8 inv = 0;

    for (y = 1; y < 256 && x != 0; y++) {
      if (aes_ref_mul ((u8) x, (u8) y) == 1) {
        inv = (u8) y;
        break;
      }
    }
    aes_ref_sbox[x] = (u8) (inv ^ aes_ref_rotl8 (inv, 1) ^ aes_ref_rotl8 (inv, 2) ^
                            aes_ref_rotl8 (inv, 3) ^ aes_ref_rotl8 (inv, 4) ^ 0x63);
  }
  aes_ref_ready = 1;
}

/* Key schedule into c->ks: 16 * (Nr + 1) bytes (at most 240); c->ks_n = Nr. */
static int aes_ref_setkey (struct crypto_cipher *c, const u8 *key, unsigned int keylen)
{
  unsigned int nk, nr, i, j;
  u8           rcon = 1;

  if (keylen != 16 && keylen != 24 && keylen != 32)
    return -EINVAL;
  aes_ref_init ();
  nk = keylen / 4;
  nr = nk + 6;
  memcpy (c->ks, key, keylen);
  for (i = nk; i < 4 * (nr + 1); i++) {
    u8 t[4];

    for (j = 0; j < 4; j++)
      t[j] = c->ks[4 * (i - 1) + j];
    if (i % nk == 0) {
      u8 t0 = t[0];

      t[0] = (u8) (aes_ref_sbox[t[1]] ^ rcon);
      t[1] = aes_ref_sbox[t[2]];
      t[2] = aes_ref_sbox[t[3]];
      t[3] = aes_ref_sbox[t0];
      rcon = aes_ref_xtime (rcon);
    } else if (nk > 6 && i % nk == 4) {
      for (j = 0; j < 4; j++)
        t[j] = aes_ref_sbox[t[j]];
    }
    for (j = 0; j < 4; j++)
      c->ks[4 * i + j] = c->ks[4 * (i - nk) + j] ^ t[j];
  }
  c->ks_n = nr;
  return 0;
}

/* The state is s[row + 4 * column], which is the input byte order. */
static void aes_ref_encrypt (struct crypto_cipher *c, u8 *dst, const u8 *src)
{
  unsigned int nr = c->ks_n;
  unsigned int rnd, i, r, col;
  u8           s[16], t[16];

  for (i = 0; i < 16; i++)
    s[i] = src[i] ^ c->ks[i];

  for (rnd = 1; rnd <= nr; rnd++) {
    /* SubBytes + ShiftRows: row r moves left by r columns */
    for (col = 0; col < 4; col++)
      for (r = 0; r < 4; r++)
        t[r + 4 * col] = aes_ref_sbox[s[r + 4 * ((col + r) % 4)]];

    if (rnd != nr) {
      /* MixColumns */
      for (col = 0; col < 4; col++) {
        u8 a0 = t[4 * col], a1 = t[4 * col + 1], a2 = t[4 * col + 2], a3 = t[4 * col + 3];

        s[4 * col]     = (u8) (aes_ref_xtime (a0) ^ aes_ref_xtime (a1) ^ a1 ^ a2 ^ a3);
        s[4 * col + 1] = (u8) (a0 ^ aes_ref_xtime (a1) ^ aes_ref_xtime (a2) ^ a2 ^ a3);
        s[4 * col + 2] = (u8) (a0 ^ a1 ^ aes_ref_xtime (a2) ^ aes_ref_xtime (a3) ^ a3);
        s[4 * col + 3] = (u8) (aes_ref_xtime (a0) ^ a0 ^ a1 ^ a2 ^ aes_ref_xtime (a3));
      }
    } else {
      memcpy (s, t, 16);
    }

    for (i = 0; i < 16; i++)
      s[i] ^= c->ks[16 * rnd + i];
  }
  memcpy (dst, s, 16);
}

/* FIPS 197 Appendix C.1 (AES-128) and C.3 (AES-256): 1 when both match. */
static int aes_ref_selfcheck (void)
{
  static const u8 pt[16] = {
    0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
    0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff
  };
  static const u8 ct128[16] = {
    0x69, 0xc4, 0xe0, 0xd8, 0x6a, 0x7b, 0x04, 0x30,
    0xd8, 0xcd, 0xb7, 0x80, 0x70, 0xb4, 0xc5, 0x5a
  };
  static const u8 ct256[16] = {
    0x8e, 0xa2, 0xb7, 0xca, 0x51, 0x67, 0x45, 0xbf,
    0xea, 0xfc, 0x49, 0x90, 0x4b, 0x49, 0x60, 0x89
  };
  static struct crypto_cipher c;
  u8           key[32], out[16];
  unsigned int i;

  for (i = 0; i < 32; i++)
    key[i] = (u8) i;

  memset (&c, 0, sizeof c);
  c.blocksize = 16;
  if (aes_ref_setkey (&c, key, 16) != 0)
    return 0;
  aes_ref_encrypt (&c, out, pt);
  if (memcmp (out, ct128, 16) != 0)
    return 0;

  memset (&c, 0, sizeof c);
  c.blocksize = 16;
  if (aes_ref_setkey (&c, key, 32) != 0)
    return 0;
  aes_ref_encrypt (&c, out, pt);
  return memcmp (out, ct256, 16) == 0;
}

#endif /* CMAC_AES_REF_H */
