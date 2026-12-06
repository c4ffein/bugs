/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* dwxgmac2_descs.c (XGMAC descriptors), compiled from the checkout.
**
** Properties:
**  1. tx_roundtrip  — prepare_tx_desc on an initialised descriptor encodes
**     buffer length, frame length, FD/LD/OWN and CIC; tx_status reads them.
**  2. tso_roundtrip — prepare_tso_tx_desc encodes both buffer lengths, the
**     TCP header length and payload length (first descriptor only).
**  3. rx_status     — on arbitrary write-back words: OWN wins, context ->
**     discard, not last -> rx_not_ls, error summary -> discard, else good;
**     only the two filter-match counters move, by one at most.
**  4. rx_hash       — get_rx_hash succeeds iff RSV is set, returns RDES1 as
**     the hash and L4 exactly for the four TCP/UDP L34T codes.
**  5. vlan_tag_ctx  — set_vlan_tag builds a context descriptor with the outer
**     tag, and the inner tag/type when asked.
**  6. rx_timestamp  — get_rx_timestamp_status is 1 iff CDA is set and the
**     next descriptor is a host-owned context descriptor with TSA, no TSD and
**     not the all-ones pattern; get_timestamp = sec * 1e9 + ns. */

#include "hegel_c.h"
#include "stmmac_shim.h"
#include "dwxgmac2_descs.c"

static void
note_desc (hegel_testcase *tc, const struct dma_desc *p)
{
  char buf[128];
  snprintf (buf, sizeof buf, "desc = %08x %08x %08x %08x",
            p->des0, p->des1, p->des2, p->des3);
  hegel_note (tc, buf);
}

static u32
draw_u32 (hegel_testcase *tc)
{
  return (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
}

static void
tx_roundtrip (hegel_testcase *tc)
{
  struct dma_desc d;
  struct stmmac_extra_stats x;
  memset (&x, 0, sizeof x);
  d.des0 = draw_u32 (tc);
  d.des1 = draw_u32 (tc);
  d.des2 = draw_u32 (tc);
  d.des3 = draw_u32 (tc);
  int is_fs = HEGEL_DRAW_BOOL ();
  int len = HEGEL_DRAW_INT (0, 0x3fff);
  bool csum = HEGEL_DRAW_BOOL ();
  bool own = HEGEL_DRAW_BOOL ();
  bool ls = HEGEL_DRAW_BOOL ();
  unsigned int tot = (unsigned int)HEGEL_DRAW_INT (0, 0x7fff);

  dwxgmac2_init_tx_desc (&d, STMMAC_RING_MODE, 0);
  dwxgmac2_prepare_tx_desc (&d, is_fs, len, csum, STMMAC_RING_MODE, own, ls, tot);
  note_desc (tc, &d);
  HEGEL_ASSERT ((int)FIELD_GET (XGMAC_TDES2_B1L, d.des2) == len, "B1L");
  HEGEL_ASSERT ((u32)FIELD_GET (XGMAC_TDES3_FL, d.des3) == tot, "FL %lu, wrote %u",
                (unsigned long)FIELD_GET (XGMAC_TDES3_FL, d.des3), tot);
  HEGEL_ASSERT (!!(d.des3 & XGMAC_TDES3_FD) == !!is_fs, "FD");
  HEGEL_ASSERT (!!(d.des3 & XGMAC_TDES3_LD) == ls, "LD");
  HEGEL_ASSERT (!!(d.des3 & XGMAC_TDES3_OWN) == own, "OWN");
  HEGEL_ASSERT ((u32)FIELD_GET (XGMAC_TDES3_CIC, d.des3) == (csum ? 3u : 0u), "CIC");
  HEGEL_ASSERT (!(d.des3 & XGMAC_TDES3_CTXT), "normal descriptor marked context");

  int st = dwxgmac2_get_tx_status (&x, &d, NULL);
  HEGEL_ASSERT (st == (own ? tx_dma_own : !ls ? tx_not_ls : tx_done), "tx status %d", st);
}

static void
tso_roundtrip (hegel_testcase *tc)
{
  struct dma_desc d;
  int is_fs = HEGEL_DRAW_BOOL ();
  int len1 = HEGEL_DRAW_INT (0, 0x3fff);
  int len2 = HEGEL_DRAW_INT (0, 0x3fff);
  bool own = HEGEL_DRAW_BOOL ();
  bool ls = HEGEL_DRAW_BOOL ();
  unsigned int hdr = (unsigned int)HEGEL_DRAW_INT (0, 15);
  unsigned int pay = (unsigned int)HEGEL_DRAW_INT (0, 0x3ffff);

  dwxgmac2_init_tx_desc (&d, STMMAC_RING_MODE, 0);
  dwxgmac2_prepare_tso_tx_desc (&d, is_fs, len1, len2, own, ls, hdr, pay);
  note_desc (tc, &d);
  HEGEL_ASSERT ((int)FIELD_GET (XGMAC_TDES2_B1L, d.des2) == len1, "B1L");
  HEGEL_ASSERT ((int)FIELD_GET (XGMAC_TDES2_B2L, d.des2) == len2, "B2L");
  HEGEL_ASSERT (!!(d.des3 & XGMAC_TDES3_LD) == ls, "LD");
  HEGEL_ASSERT (!!(d.des3 & XGMAC_TDES3_OWN) == own, "OWN");
  if (is_fs) {
    HEGEL_ASSERT (d.des3 & XGMAC_TDES3_TSE, "TSE");
    HEGEL_ASSERT (d.des3 & XGMAC_TDES3_FD, "FD");
    HEGEL_ASSERT ((u32)FIELD_GET (XGMAC_TDES3_THL, d.des3) == hdr, "THL %lu, wrote %u",
                  (unsigned long)FIELD_GET (XGMAC_TDES3_THL, d.des3), hdr);
    HEGEL_ASSERT ((u32)FIELD_GET (XGMAC_TDES3_TPL, d.des3) == pay, "TPL %lu, wrote %u",
                  (unsigned long)FIELD_GET (XGMAC_TDES3_TPL, d.des3), pay);
  } else {
    HEGEL_ASSERT (!(d.des3 & XGMAC_TDES3_FD), "FD on a later descriptor");
  }
}

static void
rx_status (hegel_testcase *tc)
{
  struct dma_desc d;
  struct stmmac_extra_stats x;
  memset (&x, 0, sizeof x);
  d.des0 = draw_u32 (tc);
  d.des1 = draw_u32 (tc);
  d.des2 = draw_u32 (tc);
  d.des3 = draw_u32 (tc);
  note_desc (tc, &d);

  int st = dwxgmac2_get_rx_status (&x, &d);
  u32 r3 = d.des3;
  int want;
  if (r3 & XGMAC_RDES3_OWN)
    want = dma_own;
  else if (r3 & XGMAC_RDES3_CTXT)
    want = discard_frame;
  else if (!(r3 & XGMAC_RDES3_LD))
    want = rx_not_ls;
  else if (r3 & XGMAC_RDES3_ES)
    want = discard_frame;
  else
    want = good_frame;
  HEGEL_ASSERT (st == want, "status %d, expected %d", st, want);
  if (want == good_frame) {
    HEGEL_ASSERT (x.l3_filter_match == !!(d.des2 & XGMAC_RDES2_L3FM), "L3FM count");
    HEGEL_ASSERT (x.l4_filter_match == !!(d.des2 & XGMAC_RDES2_L4FM), "L4FM count");
  } else {
    HEGEL_ASSERT (x.l3_filter_match == 0 && x.l4_filter_match == 0,
                  "filter counters moved for a non-good frame");
  }
  int fl = dwxgmac2_get_rx_frame_len (&d, 0);
  HEGEL_ASSERT (fl >= 0 && fl <= 0x3fff, "frame length %d", fl);
}

static void
rx_hash (hegel_testcase *tc)
{
  struct dma_desc d;
  memset (&d, 0, sizeof d);
  d.des1 = draw_u32 (tc);
  bool rsv = HEGEL_DRAW_BOOL ();
  u32 l34t = (u32)HEGEL_DRAW_INT (0, 15);
  d.des3 = (rsv ? XGMAC_RDES3_RSV : 0) | FIELD_PREP (XGMAC_RDES3_L34T, l34t);
  note_desc (tc, &d);

  u32 hash = 0xdeadbeef;
  enum pkt_hash_types type = PKT_HASH_TYPE_NONE;
  int r = dwxgmac2_get_rx_hash (&d, &hash, &type);
  if (!rsv) {
    HEGEL_ASSERT (r == -EINVAL, "no RSV but returned %d", r);
    HEGEL_ASSERT (hash == 0xdeadbeef && type == PKT_HASH_TYPE_NONE, "outputs written");
    return;
  }
  HEGEL_ASSERT (r == 0, "RSV set but returned %d", r);
  HEGEL_ASSERT (hash == d.des1, "hash %08x, RDES1 %08x", hash, d.des1);
  bool l4 = l34t == XGMAC_L34T_IP4TCP || l34t == XGMAC_L34T_IP4UDP
            || l34t == XGMAC_L34T_IP6TCP || l34t == XGMAC_L34T_IP6UDP;
  HEGEL_ASSERT (type == (l4 ? PKT_HASH_TYPE_L4 : PKT_HASH_TYPE_L3),
                "L34T %u: hash type %d", l34t, (int)type);
}

static void
vlan_tag_ctx (hegel_testcase *tc)
{
  struct dma_desc d;
  d.des0 = draw_u32 (tc);
  d.des1 = draw_u32 (tc);
  d.des2 = draw_u32 (tc);
  d.des3 = draw_u32 (tc);
  u16 tag = (u16)HEGEL_DRAW_INT (0, 0xffff);
  u16 itag = (u16)HEGEL_DRAW_INT (0, 0xffff);
  u32 itype = (u32)HEGEL_DRAW_INT (0, 3);

  dwxgmac2_set_vlan_tag (&d, tag, itag, itype);
  note_desc (tc, &d);
  HEGEL_ASSERT (d.des0 == 0 && d.des1 == 0, "des0/1 not cleared");
  HEGEL_ASSERT ((d.des3 & XGMAC_TDES3_VT) == tag, "outer tag");
  HEGEL_ASSERT ((d.des3 & XGMAC_TDES3_VLTV) && (d.des3 & XGMAC_TDES3_CTXT), "VLTV/CTXT");
  HEGEL_ASSERT (!(d.des3 & XGMAC_TDES3_OWN), "OWN set");
  if (itype) {
    HEGEL_ASSERT ((u32)FIELD_GET (XGMAC_TDES2_IVT, d.des2) == itag, "inner tag");
    HEGEL_ASSERT ((u32)FIELD_GET (XGMAC_TDES3_IVTIR, d.des3) == itype, "inner type");
    HEGEL_ASSERT (d.des3 & XGMAC_TDES3_IVLTV, "IVLTV");
  } else {
    HEGEL_ASSERT (d.des2 == 0 && !(d.des3 & XGMAC_TDES3_IVLTV), "inner fields set");
  }
}

static void
rx_timestamp (hegel_testcase *tc)
{
  struct dma_desc p, n;
  memset (&p, 0, sizeof p);
  memset (&n, 0, sizeof n);
  bool cda = HEGEL_DRAW_BOOL ();
  bool own = HEGEL_DRAW_BOOL ();
  bool ctxt = HEGEL_DRAW_BOOL ();
  bool tsa = HEGEL_DRAW_BOOL ();
  bool tsd = HEGEL_DRAW_BOOL ();
  bool corrupt = HEGEL_DRAW_BOOL ();
  u32 ns = corrupt ? 0xffffffffu : (u32)HEGEL_DRAW_INT (0, 999999999);
  u32 sec = corrupt ? 0xffffffffu : draw_u32 (tc);
  p.des3 = XGMAC_RDES3_LD | (cda ? XGMAC_RDES3_CDA : 0);
  n.des0 = ns;
  n.des1 = sec;
  n.des3 = (own ? XGMAC_RDES3_OWN : 0) | (ctxt ? XGMAC_RDES3_CTXT : 0)
           | (tsa ? XGMAC_RDES3_TSA : 0) | (tsd ? XGMAC_RDES3_TSD : 0);
  note_desc (tc, &p);
  note_desc (tc, &n);

  int r = dwxgmac2_get_rx_timestamp_status (&p, &n, 0);
  int want = cda && !own && ctxt && tsa && !tsd && !corrupt;
  HEGEL_ASSERT (r == want, "status %d, expected %d", r, want);
  if (want) {
    u64 ts = 0;
    dwxgmac2_get_timestamp (&n, 0, &ts);
    HEGEL_ASSERT (ts == (u64)sec * 1000000000ULL + ns, "timestamp %llu",
                  (unsigned long long)ts);
  }
}

int
main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (tx_roundtrip, 1000);
  rc |= hegel_run_test_result_n (tso_roundtrip, 1000);
  rc |= hegel_run_test_result_n (rx_status, 2000);
  rc |= hegel_run_test_result_n (rx_hash, 500);
  rc |= hegel_run_test_result_n (vlan_tag_ctx, 500);
  rc |= hegel_run_test_result_n (rx_timestamp, 1000);
  return rc;
}
