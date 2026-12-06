/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* dwmac4_descs.c (GMAC4/5 descriptor helpers), compiled from the checkout.
**
** Properties:
**  1. tx_roundtrip   — prepare_tx_desc on a fresh descriptor encodes every
**     argument in its field (buffer length, frame length, FD/LD/OWN, CIC)
**     and tx_status reads OWN / LD back the way it was written.
**  2. tso_roundtrip  — same for prepare_tso_tx_desc (two buffer lengths,
**     TCP header length, payload length).
**  3. rx_status      — on arbitrary write-back words: OWN wins, context
**     descriptors are discarded, non-last segments are rx_not_ls, the return
**     is a combination of the documented statuses, and no counter moves by
**     more than one.
**  4. rx_filter_stats — the "L3/L4 filter number matched" counter moves iff
**     the descriptor's L3L4FM field (RDES2[31:29] in the GMAC4/5 databook's
**     normal write-back layout) is non-zero.  See the wiki suspect: the
**     driver masks RDES2[27:26], which are L3FM and a MADRM bit.
**  5. vlan_tag_ctx   — set_vlan_tag builds a context descriptor holding the
**     outer and inner tags and type.
**  6. rx_timestamp   — get_rx_timestamp_status: 1 iff the normal descriptor
**     says a timestamp is available and the context descriptor that follows
**     is ready and not the all-ones "corrupted" pattern; get_timestamp
**     returns sec * 1e9 + ns. */

#include "hegel_c.h"
#include "stmmac_shim.h"
#include "dwmac4_descs.c"

#define NSTATS (sizeof (struct stmmac_extra_stats) / sizeof (unsigned long))

static void
note_desc (hegel_testcase *tc, const struct dma_desc *p)
{
  char buf[128];
  snprintf (buf, sizeof buf, "desc = %08x %08x %08x %08x",
            p->des0, p->des1, p->des2, p->des3);
  hegel_note (tc, buf);
}

static void
tx_roundtrip (hegel_testcase *tc)
{
  struct dma_desc d;
  struct stmmac_extra_stats x;
  memset (&x, 0, sizeof x);
  /* Start from whatever a previous use left behind, as the ring does. */
  d.des0 = (u32)HEGEL_DRAW_U64 (0, UINT32_MAX);
  d.des1 = (u32)HEGEL_DRAW_U64 (0, UINT32_MAX);
  d.des2 = (u32)HEGEL_DRAW_U64 (0, UINT32_MAX);
  d.des3 = (u32)HEGEL_DRAW_U64 (0, UINT32_MAX);
  int is_fs = HEGEL_DRAW_BOOL ();
  int len = HEGEL_DRAW_INT (0, 0x3fff);
  bool csum = HEGEL_DRAW_BOOL ();
  bool own = HEGEL_DRAW_BOOL ();
  bool ls = HEGEL_DRAW_BOOL ();
  unsigned int tot = (unsigned int)HEGEL_DRAW_INT (0, 0x7fff);
  bool ic = HEGEL_DRAW_BOOL ();

  dwmac4_rd_init_tx_desc (&d, STMMAC_RING_MODE, 0);
  HEGEL_ASSERT (d.des0 == 0 && d.des1 == 0 && d.des2 == 0 && d.des3 == 0,
                "init_tx_desc left bits set");
  dwmac4_rd_prepare_tx_desc (&d, is_fs, len, csum, STMMAC_RING_MODE, own, ls, tot);
  if (ic)
    dwmac4_rd_set_tx_ic (&d);
  note_desc (tc, &d);

  HEGEL_ASSERT ((u32)FIELD_GET (TDES2_BUFFER1_SIZE_MASK, d.des2) == (u32)len,
                "buffer1 length %lu, wrote %d",
                (unsigned long)FIELD_GET (TDES2_BUFFER1_SIZE_MASK, d.des2), len);
  HEGEL_ASSERT (!!(d.des2 & TDES2_INTERRUPT_ON_COMPLETION) == ic, "IOC bit wrong");
  HEGEL_ASSERT ((u32)FIELD_GET (TDES3_PACKET_SIZE_MASK, d.des3) == tot,
                "frame length %lu, wrote %u",
                (unsigned long)FIELD_GET (TDES3_PACKET_SIZE_MASK, d.des3), tot);
  HEGEL_ASSERT (!!(d.des3 & TDES3_FIRST_DESCRIPTOR) == !!is_fs, "FD bit wrong");
  HEGEL_ASSERT (!!(d.des3 & TDES3_LAST_DESCRIPTOR) == ls, "LD bit wrong");
  HEGEL_ASSERT (!!(d.des3 & TDES3_OWN) == own, "OWN bit wrong");
  HEGEL_ASSERT ((u32)FIELD_GET (TDES3_CHECKSUM_INSERTION_MASK, d.des3)
                == (csum ? TX_CIC_FULL : 0), "CIC field wrong");

  int st = dwmac4_wrback_get_tx_status (&x, &d, NULL);
  if (own)
    HEGEL_ASSERT (st == tx_dma_own, "owned descriptor: status %d", st);
  else if (!ls)
    HEGEL_ASSERT (st == tx_not_ls, "non-last descriptor: status %d", st);
  else
    HEGEL_ASSERT (st == tx_done, "clean last descriptor: status %d", st);

  dwmac4_release_tx_desc (&d, STMMAC_RING_MODE);
  HEGEL_ASSERT (d.des0 == 0 && d.des1 == 0 && d.des2 == 0 && d.des3 == 0,
                "release_tx_desc left bits set");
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

  dwmac4_rd_init_tx_desc (&d, STMMAC_RING_MODE, 0);
  dwmac4_rd_prepare_tso_tx_desc (&d, is_fs, len1, len2, own, ls, hdr, pay);
  note_desc (tc, &d);

  HEGEL_ASSERT ((int)FIELD_GET (TDES2_BUFFER1_SIZE_MASK, d.des2) == len1, "buf1 len");
  HEGEL_ASSERT ((int)FIELD_GET (TDES2_BUFFER2_SIZE_MASK, d.des2) == len2, "buf2 len");
  HEGEL_ASSERT (!!(d.des3 & TDES3_FIRST_DESCRIPTOR) == !!is_fs, "FD");
  HEGEL_ASSERT (!!(d.des3 & TDES3_LAST_DESCRIPTOR) == ls, "LD");
  HEGEL_ASSERT (!!(d.des3 & TDES3_OWN) == own, "OWN");
  if (is_fs) {
    HEGEL_ASSERT (d.des3 & TDES3_TCP_SEGMENTATION_ENABLE, "TSE not set on first desc");
    HEGEL_ASSERT ((u32)FIELD_GET (TDES3_SLOT_NUMBER_MASK, d.des3) == hdr,
                  "TCP header length field %lu, wrote %u",
                  (unsigned long)FIELD_GET (TDES3_SLOT_NUMBER_MASK, d.des3), hdr);
    HEGEL_ASSERT ((u32)FIELD_GET (TDES3_TCP_PKT_PAYLOAD_MASK, d.des3) == pay,
                  "TCP payload field %lu, wrote %u",
                  (unsigned long)FIELD_GET (TDES3_TCP_PKT_PAYLOAD_MASK, d.des3), pay);
  } else {
    HEGEL_ASSERT (!(d.des3 & TDES3_TCP_SEGMENTATION_ENABLE), "TSE set on a later desc");
  }
}

static void
rx_status (hegel_testcase *tc)
{
  struct dma_desc d;
  struct stmmac_extra_stats x, before;
  d.des0 = (u32)HEGEL_DRAW_U64 (0, UINT32_MAX);
  d.des1 = (u32)HEGEL_DRAW_U64 (0, UINT32_MAX);
  d.des2 = (u32)HEGEL_DRAW_U64 (0, UINT32_MAX);
  d.des3 = (u32)HEGEL_DRAW_U64 (0, UINT32_MAX);
  note_desc (tc, &d);
  memset (&x, 0, sizeof x);
  before = x;

  int st = dwmac4_wrback_get_rx_status (&x, &d);

  const unsigned long *a = (const unsigned long *)&before;
  const unsigned long *b = (const unsigned long *)&x;
  size_t moved = 0;
  for (size_t i = 0; i < NSTATS; i++) {
    HEGEL_ASSERT (b[i] - a[i] <= 1, "counter %zu moved by %lu", i, b[i] - a[i]);
    moved += b[i] != a[i];
  }

  if (d.des3 & RDES3_OWN) {
    HEGEL_ASSERT (st == dma_own, "owned: status %d", st);
    HEGEL_ASSERT (moved == 0, "owned descriptor touched %zu counters", moved);
    return;
  }
  if (d.des3 & RDES3_CONTEXT_DESCRIPTOR) {
    HEGEL_ASSERT (st == discard_frame, "context: status %d", st);
    HEGEL_ASSERT (moved == 0, "context descriptor touched %zu counters", moved);
    return;
  }
  if (!(d.des3 & RDES3_LAST_DESCRIPTOR)) {
    HEGEL_ASSERT (st == rx_not_ls, "not last: status %d", st);
    return;
  }
  HEGEL_ASSERT ((st & ~(discard_frame | csum_none)) == 0, "unexpected status bits %d", st);
  if (d.des3 & RDES3_ERROR_SUMMARY)
    HEGEL_ASSERT (st & discard_frame, "error summary not discarded: %d", st);
  if (d.des2 & (RDES2_SA_FILTER_FAIL | RDES2_DA_FILTER_FAIL))
    HEGEL_ASSERT (st == discard_frame, "filter fail: status %d", st);
  if (d.des1 & (RDES1_IP_HDR_ERROR | RDES1_IP_PAYLOAD_ERROR))
    HEGEL_ASSERT (st & (csum_none | discard_frame), "IP error but csum trusted: %d", st);
}

static void
rx_filter_stats (hegel_testcase *tc)
{
  struct dma_desc d;
  struct stmmac_extra_stats x;
  memset (&x, 0, sizeof x);
  /* A clean, last, host-owned normal write-back descriptor: only RDES2's
  ** filter-status bits are drawn. */
  d.des0 = 0;
  d.des1 = 0;
  d.des3 = RDES3_LAST_DESCRIPTOR | RDES3_FIRST_DESCRIPTOR | 64;
  u32 l3fm = HEGEL_DRAW_BOOL ();
  u32 l4fm = HEGEL_DRAW_BOOL ();
  u32 madrm = (u32)HEGEL_DRAW_INT (0, 255);    /* RDES2[26:19] */
  u32 l3l4fm = (u32)HEGEL_DRAW_INT (0, 7);     /* RDES2[31:29] */
  d.des2 = (l3l4fm << 29) | (l4fm << 28) | (l3fm << 27) | (madrm << 19);
  note_desc (tc, &d);

  (void)dwmac4_wrback_get_rx_status (&x, &d);
  HEGEL_ASSERT (x.l3_filter_match == l3fm, "L3FM counted %lu", x.l3_filter_match);
  HEGEL_ASSERT (x.l4_filter_match == l4fm, "L4FM counted %lu", x.l4_filter_match);
  HEGEL_ASSERT (x.l3_l4_filter_no_match == (l3l4fm != 0),
                "L3L4FM=%u (L3FM=%u, MADRM=0x%02x): l3_l4_filter_no_match counted %lu",
                l3l4fm, l3fm, madrm, x.l3_l4_filter_no_match);
}

static void
vlan_tag_ctx (hegel_testcase *tc)
{
  struct dma_desc d;
  d.des0 = (u32)HEGEL_DRAW_U64 (0, UINT32_MAX);
  d.des1 = (u32)HEGEL_DRAW_U64 (0, UINT32_MAX);
  d.des2 = (u32)HEGEL_DRAW_U64 (0, UINT32_MAX);
  d.des3 = (u32)HEGEL_DRAW_U64 (0, UINT32_MAX);
  u16 tag = (u16)HEGEL_DRAW_INT (0, 0xffff);
  u16 itag = (u16)HEGEL_DRAW_INT (0, 0xffff);
  u32 itype = (u32)HEGEL_DRAW_INT (0, 3);

  dwmac4_set_vlan_tag (&d, tag, itag, itype);
  note_desc (tc, &d);
  HEGEL_ASSERT (d.des0 == 0 && d.des1 == 0, "des0/des1 not cleared");
  HEGEL_ASSERT ((d.des3 & TDES3_VLAN_TAG) == tag, "outer tag %x, wrote %x",
                (unsigned)(d.des3 & TDES3_VLAN_TAG), tag);
  HEGEL_ASSERT (d.des3 & TDES3_VLTV, "VLTV not set");
  HEGEL_ASSERT (d.des3 & TDES3_CONTEXT_TYPE, "not a context descriptor");
  HEGEL_ASSERT (!(d.des3 & TDES3_OWN), "OWN set by set_vlan_tag");
  if (itype) {
    HEGEL_ASSERT ((u32)FIELD_GET (TDES3_IVTIR_MASK, d.des3) == itype, "inner type");
    HEGEL_ASSERT (d.des3 & TDES3_IVLTV, "IVLTV not set");
    HEGEL_ASSERT ((u32)FIELD_GET (TDES2_IVT_MASK, d.des2) == itag, "inner tag");
  } else {
    HEGEL_ASSERT (d.des2 == 0, "des2 not cleared without inner tag");
    HEGEL_ASSERT (!(d.des3 & TDES3_IVLTV), "IVLTV set without inner tag");
  }
}

static void
rx_timestamp (hegel_testcase *tc)
{
  struct dma_desc p, ctx;
  bool rs1v = HEGEL_DRAW_BOOL ();
  bool tsa = HEGEL_DRAW_BOOL ();
  bool ctx_own = HEGEL_DRAW_BOOL ();
  bool ctx_is_ctx = HEGEL_DRAW_BOOL ();
  bool corrupt = HEGEL_DRAW_BOOL ();
  u32 ns = corrupt ? 0xffffffffu : (u32)HEGEL_DRAW_INT (0, 999999999);
  u32 sec = corrupt ? 0xffffffffu : (u32)HEGEL_DRAW_U64 (0, UINT32_MAX);

  memset (&p, 0, sizeof p);
  memset (&ctx, 0, sizeof ctx);
  p.des3 = RDES3_LAST_DESCRIPTOR | (rs1v ? RDES3_RDES1_VALID : 0);
  p.des1 = tsa ? RDES1_TIMESTAMP_AVAILABLE : 0;
  ctx.des0 = ns;
  ctx.des1 = sec;
  ctx.des3 = (ctx_own ? RDES3_OWN : 0) | (ctx_is_ctx ? RDES3_CONTEXT_DESCRIPTOR : 0);
  note_desc (tc, &p);
  note_desc (tc, &ctx);

  int r = dwmac4_wrback_get_rx_timestamp_status (&p, &ctx, 0);
  int want = rs1v && tsa && !ctx_own && ctx_is_ctx && !corrupt;
  HEGEL_ASSERT (r == want, "timestamp status %d, expected %d", r, want);

  if (want) {
    u64 ts = 0;
    dwmac4_get_timestamp (&ctx, 0, &ts);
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
  rc |= hegel_run_test_result_n (rx_filter_stats, 500);
  rc |= hegel_run_test_result_n (vlan_tag_ctx, 500);
  rc |= hegel_run_test_result_n (rx_timestamp, 1000);
  return rc;
}
