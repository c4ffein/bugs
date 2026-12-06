/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* net/xfrm/xfrm_hash.h, the policy/state hash functions (with the
** kernel's include/linux/jhash.h):
**   1. bucket agreement: a policy whose selector has prefix lengths
**      (pd, ps) >= the table's thresholds (dbits, sbits) is filed by
**      __sel_hash; every packet whose addresses match that selector (same
**      first pd / ps bits, anything after) is looked up by __addr_hash and
**      must land in the same bucket.  A selector shorter than the
**      thresholds gets the sentinel hmask + 1 (the "inexact" list);
**   2. range: every other hash (__xfrm_dst_hash, __xfrm_src_hash,
**      __xfrm_spi_hash, __xfrm_seq_hash, __idx_hash) is <= hmask;
**   3. bounds: thresholds as validated by xfrm_user (v4 <= 32, v6 <= 128)
**      never make __xfrm6_pref_hash read past the 16-byte address (the
**      addresses live in exact-size heap blocks, ASan). */
#include "hegel_c.h"
#include "shim/xshim.h"
#include <linux/xfrm.h>
#include "net/xfrm/xfrm_hash.h"

void xshim_bug (const char *cond, const char *file, int line)
{
  static char msg[256];
  snprintf (msg, sizeof msg, "kernel BUG/WARN(%s) at %s:%d", cond, file, line);
  hegel_fail_with_origin ("kernel BUG/WARN", msg);
}

static void draw_addr (hegel_testcase *tc, xfrm_address_t *a, bool v6)
{
  memset (a, 0, sizeof *a);
  for (int i = 0; i < (v6 ? 4 : 1); i++)
    a->a6[i] = htonl ((u32) hegel_draw_u64 (tc, 0, UINT32_MAX));
}

/* out = first p bits of base, the rest drawn */
static void draw_matching (hegel_testcase *tc, xfrm_address_t *out, const xfrm_address_t *base,
                           unsigned int p, bool v6)
{
  memset (out, 0, sizeof *out);
  for (int i = 0; i < (v6 ? 4 : 1); i++) {
    unsigned int lo = 32u * i;
    u32 keep;
    if (p >= lo + 32) keep = 0xFFFFFFFFu;
    else if (p <= lo) keep = 0;
    else keep = 0xFFFFFFFFu << (32 - (p - lo));
    u32 rnd = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
    out->a6[i] = htonl ((ntohl (base->a6[i]) & keep) | (rnd & ~keep));
  }
}

static void test_buckets (hegel_testcase *tc)
{
  bool v6 = hegel_draw_bool (tc);
  unsigned short family = v6 ? AF_INET6 : AF_INET;
  unsigned int maxb = v6 ? 128 : 32;
  unsigned int hbits = (unsigned int) hegel_draw_int (tc, 0, 20);
  unsigned int hmask = (1u << hbits) - 1;
  u8 dbits = (u8) hegel_draw_int (tc, 0, (int) maxb);
  u8 sbits = (u8) hegel_draw_int (tc, 0, (int) maxb);

  struct xfrm_selector *sel = malloc (sizeof *sel);
  memset (sel, 0, sizeof *sel);
  sel->family = family;
  draw_addr (tc, &sel->daddr, v6);
  draw_addr (tc, &sel->saddr, v6);
  sel->prefixlen_d = (u8) hegel_draw_int (tc, 0, (int) maxb);
  sel->prefixlen_s = (u8) hegel_draw_int (tc, 0, (int) maxb);

  char note[160];
  snprintf (note, sizeof note, "family %u hmask 0x%x dbits %u sbits %u sel /%u /%u", family,
            hmask, dbits, sbits, sel->prefixlen_d, sel->prefixlen_s);
  hegel_note (tc, note);

  unsigned int hs = __sel_hash (sel, family, hmask, dbits, sbits);
  if (sel->prefixlen_d < dbits || sel->prefixlen_s < sbits) {
    HEGEL_ASSERT (hs == hmask + 1, "short selector got bucket %u, not the sentinel %u",
                  hs, hmask + 1);
    free (sel);
    return;
  }
  HEGEL_ASSERT (hs <= hmask, "__sel_hash %u > hmask %u", hs, hmask);

  xfrm_address_t *pd = malloc (sizeof *pd), *ps = malloc (sizeof *ps);
  int pkts = hegel_draw_int (tc, 1, 4);
  for (int k = 0; k < pkts; k++) {
    draw_matching (tc, pd, &sel->daddr, sel->prefixlen_d, v6);
    draw_matching (tc, ps, &sel->saddr, sel->prefixlen_s, v6);
    unsigned int ha = __addr_hash (pd, ps, family, hmask, dbits, sbits);
    HEGEL_ASSERT (ha == hs, "packet matching the selector hashed to %u, policy filed at %u",
                  ha, hs);
  }
  free (pd);
  free (ps);
  free (sel);
}

static void test_ranges (hegel_testcase *tc)
{
  bool v6 = hegel_draw_bool (tc);
  unsigned short family = hegel_draw_int (tc, 0, 3) == 0 ? (unsigned short) hegel_draw_int (tc, 0, 40)
                                                          : (v6 ? AF_INET6 : AF_INET);
  unsigned int hmask = (1u << hegel_draw_int (tc, 0, 20)) - 1;
  xfrm_address_t *d = malloc (sizeof *d), *s = malloc (sizeof *s);
  draw_addr (tc, d, true);
  draw_addr (tc, s, true);
  u32 reqid = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  __be32 spi = htonl ((u32) hegel_draw_u64 (tc, 0, UINT32_MAX));
  u8 proto = (u8) hegel_draw_int (tc, 0, 255);
  u32 seq = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  HEGEL_ASSERT (__xfrm_dst_hash (d, s, reqid, family, hmask) <= hmask, "dst hash out of range");
  HEGEL_ASSERT (__xfrm_src_hash (d, s, family, hmask) <= hmask, "src hash out of range");
  HEGEL_ASSERT (__xfrm_spi_hash (d, spi, proto, family, hmask) <= hmask, "spi hash out of range");
  HEGEL_ASSERT (__xfrm_seq_hash (seq, hmask) <= hmask, "seq hash out of range");
  HEGEL_ASSERT (__idx_hash (seq, hmask) <= hmask, "idx hash out of range");
  free (d);
  free (s);
}

int main (void)
{
  hegel_run_test_n (test_buckets, 2000);
  hegel_run_test_n (test_ranges, 500);
  return 0;
}
