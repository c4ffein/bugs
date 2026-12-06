/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Size gates of hpre_crypto.c, over their whole input domain.
**  - hpre_rsa_key_size_is_support(len): true iff len bytes is a 1024/2048/3072/4096-bit
**    modulus, i.e. len in {128, 256, 384, 512}.  The function computes len << 3 in
**    unsigned int, so a len >= 2^29 wraps; such a len must still be rejected (it is
**    the stripped modulus length of an attacker-sized key, size_t truncated to u32).
**  - hpre_is_dh_params_length_valid(bits): 0 iff bits in {768,1024,1536,2048,3072,4096}.
**  - curve tables: hpre_ecdh_supported_curve(id) != 0 iff hpre_ecdh_get_curvesz(id) != 0,
**    and the curve size always fits the hardware key size. */
#include "hpre_harness.h"

static unsigned int
draw_len_near (hegel_testcase *tc, const unsigned int *good, int ngood)
{
  switch (HEGEL_DRAW_INT (0, 3)) {
  case 0:  return good[HEGEL_DRAW_INT (0, ngood - 1)];
  case 1:  return good[HEGEL_DRAW_INT (0, ngood - 1)] + (unsigned int) HEGEL_DRAW_INT (-2, 2);
  case 2:  /* same low bits, high bits set: wraps when shifted */
    return good[HEGEL_DRAW_INT (0, ngood - 1)]
           + ((unsigned int) HEGEL_DRAW_INT (1, 7) << 29);
  default: return (unsigned int) HEGEL_DRAW_U64 (0, UINT32_MAX);
  }
}

static void
test_rsa_size (hegel_testcase *tc)
{
  static const unsigned int good[] = { 128, 256, 384, 512 };
  unsigned int len = draw_len_near (tc, good, 4);
  bool want = len == 128 || len == 256 || len == 384 || len == 512;
  bool got = hpre_rsa_key_size_is_support (len);
  HEGEL_ASSERT (got == want, "hpre_rsa_key_size_is_support(%u = %#x) = %d, expected %d",
                len, len, got, want);
}

static void
test_dh_size (hegel_testcase *tc)
{
  static const unsigned int good[] = { 768, 1024, 1536, 2048, 3072, 4096 };
  unsigned int bits = draw_len_near (tc, good, 6);
  bool want = bits == 768 || bits == 1024 || bits == 1536 || bits == 2048 || bits == 3072
              || bits == 4096;
  int got = hpre_is_dh_params_length_valid (bits);
  HEGEL_ASSERT ((got == 0) == want && (got == 0 || got == -EINVAL),
                "hpre_is_dh_params_length_valid(%u) = %d, expected %s", bits, got,
                want ? "0" : "-EINVAL");
}

static void
test_curve_tables (hegel_testcase *tc)
{
  unsigned short id = (unsigned short) (HEGEL_DRAW_BOOL () ? HEGEL_DRAW_INT (0, 6)
                                                           : HEGEL_DRAW_INT (0, 65535));
  unsigned int hw = hpre_ecdh_supported_curve (id);
  unsigned int cs = hpre_ecdh_get_curvesz (id);
  HEGEL_ASSERT ((hw != 0) == (cs != 0), "id %u: hw size %u, curve size %u", id, hw, cs);
  HEGEL_ASSERT (cs <= hw, "id %u: curve size %u exceeds hw key size %u", id, cs, hw);
  HEGEL_ASSERT (cs <= HPRE_ECC_MAX_KSZ, "id %u: curve size %u > HPRE_ECC_MAX_KSZ", id, cs);
  if (cs) {
    const struct ecc_curve *c = ecc_get_curve (id);
    HEGEL_ASSERT (c != NULL, "id %u supported but no curve", id);
    HEGEL_ASSERT (c->nbits / 8 == cs, "id %u: curve has %u bits, size table says %u bytes",
                  id, c->nbits, cs);
  }
}

int
main (void)
{
  hegel_suite *s = hegel_suite_new ();
  hegel_suite_add (s, "rsa_key_size_is_support", test_rsa_size);
  hegel_suite_add (s, "dh_params_length_valid", test_dh_size);
  hegel_suite_add (s, "ecdh_curve_tables", test_curve_tables);
  int rc = hegel_suite_run (s);
  hegel_suite_free (s);
  return rc;
}
