/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* RSA key generator for the hpre tests: fills the harness's stub_rsa_key (what
** rsa_parse_{pub,priv}_key hand to the driver) with fields shaped like the BER decoder
** produces them (crypto/rsa_helper.c: every field 1..n_sz raw bytes, n possibly with
** leading 0x00 bytes), and computes the driver-independent expectations.
** Include after hpre_harness.h. */
#ifndef HPRE_RSA_GEN_H
#define HPRE_RSA_GEN_H

#define HEGEL_DRAW_USIZE(lo, hi) hegel_draw_usize ((tc), (lo), (hi))

#define RSA_NFIELDS 8
enum { F_N, F_E, F_D, F_P, F_Q, F_DP, F_DQ, F_QINV };

typedef struct {
  const u8 *raw[RSA_NFIELDS];
  size_t raw_len[RSA_NFIELDS];
  const u8 *val[RSA_NFIELDS];      /* raw with leading zeros dropped */
  size_t val_len[RSA_NFIELDS];
  int key_sz;                      /* stripped modulus length */
  bool supported;
  bool priv;
  bool crt;                        /* driver's CRT verdict (u16 sum of raw sizes > 5) */
  int expect;                      /* hpre_rsa_setkey's expected return */
} rsa_case;

static bool
rsa_size_ok (size_t len)
{
  return len == 128 || len == 256 || len == 384 || len == 512;
}

/* raw field of raw_len bytes, the first zl of them zero, the next one non-zero */
static void
rsa_field (hegel_testcase *tc, rsa_case *k, int f, size_t raw_len, size_t zl)
{
  u8 *b = hegel_alloc (tc, raw_len ? raw_len : 1);
  if (zl > raw_len)
    zl = raw_len;
  for (size_t i = 0; i < raw_len; i++)
    b[i] = i < zl ? 0 : (u8) HEGEL_DRAW_INT (i == zl ? 1 : 0, 255);
  k->raw[f] = b;
  k->raw_len[f] = raw_len;
  k->val[f] = b + zl;
  k->val_len[f] = raw_len - zl;
}

/* A field of length 1..max_raw raw bytes, mostly a plausible stripped length
** in [1, want_max], occasionally zero-valued or over-long. */
static void
rsa_field_draw (hegel_testcase *tc, rsa_case *k, int f, size_t max_raw, size_t want_max)
{
  if (want_max < 1)
    want_max = 1;
  if (want_max > max_raw)
    want_max = max_raw;
  switch (HEGEL_DRAW_INT (0, 7)) {
  case 0: {                         /* all zero */
    size_t l = HEGEL_DRAW_USIZE (1, max_raw < 4 ? max_raw : 4);
    rsa_field (tc, k, f, l, l);
    break;
  }
  case 1: {                         /* anything the decoder allows */
    size_t l = HEGEL_DRAW_USIZE (1, max_raw);
    rsa_field (tc, k, f, l, HEGEL_DRAW_USIZE (0, l));
    break;
  }
  default: {                        /* plausible: stripped length 1..want_max */
    size_t v = HEGEL_DRAW_BOOL () ? HEGEL_DRAW_USIZE (1, want_max < 4 ? want_max : 4)
                                  : HEGEL_DRAW_USIZE (1, want_max);
    size_t zl = HEGEL_DRAW_USIZE (0, max_raw - v < 1 ? max_raw - v : 1);
    rsa_field (tc, k, f, v + zl, zl);
    break;
  }
  }
}


/* Generate a key.  unbalanced: a private CRT key whose primes have different sizes
** (p longer than half the modulus) but is otherwise well formed. */
static void
rsa_case_draw (hegel_testcase *tc, rsa_case *k, bool priv, bool unbalanced)
{
  static const int sizes[] = { 128, 256, 384, 512 };
  memset (k, 0, sizeof *k);
  k->priv = priv;
  int key_sz = (!unbalanced && HEGEL_DRAW_INT (0, 4) == 0) ? HEGEL_DRAW_INT (1, 600)
                                                           : sizes[HEGEL_DRAW_INT (0, 3)];
  size_t nz = (size_t) HEGEL_DRAW_INT (0, 2);
  rsa_field (tc, k, F_N, key_sz + nz, nz);
  size_t n_sz = k->raw_len[F_N];
  k->key_sz = key_sz;
  k->supported = rsa_size_ok ((size_t) key_sz);
  size_t half = (size_t) key_sz / 2;

  if (!unbalanced) {
    rsa_field_draw (tc, k, F_E, n_sz, 3);
    if (priv) {
      rsa_field_draw (tc, k, F_D, n_sz, key_sz);
      if (HEGEL_DRAW_INT (0, 5) == 0) {        /* degenerate 1-byte CRT fields: N-CRT */
        for (int f = F_P; f <= F_QINV; f++)
          rsa_field (tc, k, f, 1, HEGEL_DRAW_BOOL () ? 1 : 0);
      } else {
        for (int f = F_P; f <= F_QINV; f++)
          rsa_field_draw (tc, k, f, n_sz, half);
      }
    }
  } else {
    /* well-formed unbalanced key: |p| in (half, key_sz - 1], |q| = key_sz - |p| */
    size_t pl = HEGEL_DRAW_USIZE (half + 1, (size_t) key_sz - 8);
    size_t ql = (size_t) key_sz - pl;
    rsa_field (tc, k, F_E, 3, 0);
    rsa_field (tc, k, F_D, (size_t) key_sz, 0);
    rsa_field (tc, k, F_P, pl, 0);
    rsa_field (tc, k, F_Q, ql, 0);
    rsa_field (tc, k, F_DP, HEGEL_DRAW_USIZE (1, pl), 0);
    rsa_field (tc, k, F_DQ, HEGEL_DRAW_USIZE (1, ql), 0);
    rsa_field (tc, k, F_QINV, HEGEL_DRAW_USIZE (1, pl), 0);
  }

  /* expectation from the driver's documented layout and size rules */
  if (!k->supported) {
    k->expect = 0;                 /* falls back to software */
  } else {
    bool bad = false;
    if (priv) {
      bad |= k->val_len[F_D] == 0 || k->val_len[F_D] > (size_t) key_sz;
      u16 sum = (u16) (k->raw_len[F_P] + k->raw_len[F_Q] + k->raw_len[F_DP]
                       + k->raw_len[F_DQ] + k->raw_len[F_QINV]);
      k->crt = sum > 5;
      if (k->crt)
        for (int f = F_P; f <= F_QINV; f++)
          bad |= k->val_len[f] == 0 || k->val_len[f] > half;
    }
    bad |= k->val_len[F_E] == 0 || k->val_len[F_E] > (size_t) key_sz;
    k->expect = bad ? -EINVAL : 0;
  }

  stub_rsa_ret = 0;
  memset (&stub_rsa_key, 0, sizeof stub_rsa_key);
  stub_rsa_key.n = k->raw[F_N];     stub_rsa_key.n_sz = k->raw_len[F_N];
  stub_rsa_key.e = k->raw[F_E];     stub_rsa_key.e_sz = k->raw_len[F_E];
  if (priv) {
    stub_rsa_key.d = k->raw[F_D];       stub_rsa_key.d_sz = k->raw_len[F_D];
    stub_rsa_key.p = k->raw[F_P];       stub_rsa_key.p_sz = k->raw_len[F_P];
    stub_rsa_key.q = k->raw[F_Q];       stub_rsa_key.q_sz = k->raw_len[F_Q];
    stub_rsa_key.dp = k->raw[F_DP];     stub_rsa_key.dp_sz = k->raw_len[F_DP];
    stub_rsa_key.dq = k->raw[F_DQ];     stub_rsa_key.dq_sz = k->raw_len[F_DQ];
    stub_rsa_key.qinv = k->raw[F_QINV]; stub_rsa_key.qinv_sz = k->raw_len[F_QINV];
  }

  char msg[200];
  snprintf (msg, sizeof msg, "%s key: n %zu raw / %d stripped, e %zu/%zu, d %zu/%zu, "
            "p %zu q %zu dp %zu dq %zu qinv %zu (stripped), crt=%d expect=%d",
            priv ? "priv" : "pub", n_sz, key_sz, k->raw_len[F_E], k->val_len[F_E],
            k->raw_len[F_D], k->val_len[F_D], k->val_len[F_P], k->val_len[F_Q],
            k->val_len[F_DP], k->val_len[F_DQ], k->val_len[F_QINV], k->crt, k->expect);
  hegel_note (tc, msg);
}

/* buf[0, slot) holds val right-aligned, zeros before it */
static bool
rsa_right_aligned (const u8 *buf, size_t slot, const u8 *val, size_t len)
{
  if (len > slot)
    return false;
  for (size_t i = 0; i < slot - len; i++)
    if (buf[i])
      return false;
  return memcmp (buf + slot - len, val, len) == 0;
}

/* An akcipher tfm bound to a fresh hpre_ctx, initialised by the driver. */
static struct crypto_akcipher *
rsa_tfm_new (hegel_testcase *tc)
{
  struct crypto_akcipher *tfm = hegel_alloc (tc, sizeof *tfm);
  tfm->ctx = hegel_alloc (tc, sizeof (struct hpre_ctx));
  stub_qp_available = 1;
  int ret = hpre_rsa_init_tfm (tfm);
  if (ret)
    hegel_health_fail ("hpre_rsa_init_tfm failed");
  return tfm;
}

#endif /* HPRE_RSA_GEN_H */
