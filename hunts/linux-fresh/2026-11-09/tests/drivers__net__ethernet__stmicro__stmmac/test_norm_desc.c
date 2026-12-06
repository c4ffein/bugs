/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* norm_desc.c (normal descriptors, GMAC 3.x without enhanced descriptors
** and MAC100) with descs_com.h, compiled from the checkout.
**
** Properties:
**  1. tx_lifecycle — on a ring slot that goes init -> (prepare -> release)*,
**     every prepare encodes its length across buffer 1/2 exactly (ring: up
**     to 2047 + 2047 bytes; chain: one buffer), FS/LS/OWN/CIC as asked, the
**     end-of-ring / chained bit survives every release, and release leaves
**     nothing else behind.
**  2. rx_init — init_rx_desc gives the DMA the descriptor (OWN), advertises
**     no more buffer than bfsize and exactly bfsize when the two size fields
**     can hold it, and sets END_RING / DISABLE_IC as asked.
**  3. rx_ring_buf2_backed — following stmmac_main.c's RX refill sequence
**     for these descriptors (init_rx_desc, then set_addr; set_sec_addr and
**     init_desc3 are not provided / not reached for normal descriptors with
**     bfsize < 16 KiB), a descriptor that advertises a non-zero buffer-2 size
**     also carries a buffer-2 address (RDES3 in ring mode).  See the wiki
**     suspect: bfsize 2048 and 4096 (MTU > ~1510, allowed up to ~3.7 KB for
**     normal descriptors) advertise buffer 2 with RDES3 never written.
**  4. rx_status — on arbitrary RDES0: OWN wins and touches no counter,
**     non-last segments are discard|rx_not_ls, otherwise good or discard
**     only, error summary always discards, counters move by at most one. */

#include "hegel_c.h"
#include "stmmac_shim.h"
#include "norm_desc.c"

#define NSTATS (sizeof (struct stmmac_extra_stats) / sizeof (unsigned long))

static void
note_desc (hegel_testcase *tc, const char *what, const struct dma_desc *p)
{
  char buf[160];
  snprintf (buf, sizeof buf, "%s: desc = %08x %08x %08x %08x", what,
            p->des0, p->des1, p->des2, p->des3);
  hegel_note (tc, buf);
}

static void
tx_lifecycle (hegel_testcase *tc)
{
  struct dma_desc d;
  struct stmmac_extra_stats x;
  memset (&d, 0, sizeof d);          /* dma_alloc_coherent memory is zeroed */
  memset (&x, 0, sizeof x);
  bool chain = HEGEL_DRAW_BOOL ();
  u8 mode = chain ? STMMAC_CHAIN_MODE : STMMAC_RING_MODE;
  int end = HEGEL_DRAW_BOOL ();
  int max_len = chain ? 2047 : 4094;

  ndesc_init_tx_desc (&d, mode, end);
  int rounds = HEGEL_DRAW_INT (1, 6);
  for (int r = 0; r < rounds; r++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    int is_fs = HEGEL_DRAW_BOOL ();
    int len = HEGEL_DRAW_INT (0, max_len);
    bool csum = HEGEL_DRAW_BOOL ();
    bool own = HEGEL_DRAW_BOOL ();
    bool ls = HEGEL_DRAW_BOOL ();
    hegel_stop_span (tc, 0);

    ndesc_prepare_tx_desc (&d, is_fs, len, csum, mode, own, ls, (unsigned)len);
    note_desc (tc, "prepared", &d);
    u32 b1 = FIELD_GET (TDES1_BUFFER1_SIZE_MASK, d.des1);
    u32 b2 = FIELD_GET (TDES1_BUFFER2_SIZE_MASK, d.des1);
    HEGEL_ASSERT (b1 + b2 == (u32)len, "round %d: buffers %u + %u, wrote %d", r, b1, b2, len);
    if (chain)
      HEGEL_ASSERT (b2 == 0, "chain mode used buffer 2 (%u)", b2);
    HEGEL_ASSERT (!!(d.des1 & TDES1_FIRST_SEGMENT) == !!is_fs, "FS");
    HEGEL_ASSERT (!!(d.des1 & TDES1_LAST_SEGMENT) == ls, "round %d: LS", r);
    HEGEL_ASSERT (!!(d.des0 & TDES0_OWN) == own, "OWN");
    HEGEL_ASSERT ((u32)FIELD_GET (TDES1_CHECKSUM_INSERTION_MASK, d.des1)
                  == (csum ? TX_CIC_FULL : 0), "CIC");
    if (chain)
      HEGEL_ASSERT (d.des1 & TDES1_SECOND_ADDRESS_CHAINED, "chained bit lost");
    else
      HEGEL_ASSERT (!!(d.des1 & TDES1_END_RING) == !!end, "round %d: END_RING", r);

    int st = ndesc_get_tx_status (&x, &d, NULL);
    if (own)
      HEGEL_ASSERT (st == tx_dma_own, "status %d for owned desc", st);
    else if (!ls)
      HEGEL_ASSERT (st == tx_not_ls, "status %d for non-last desc", st);
    else
      HEGEL_ASSERT (st == tx_done, "status %d for clean desc", st);

    ndesc_release_tx_desc (&d, mode);
    note_desc (tc, "released", &d);
    u32 keep = chain ? TDES1_SECOND_ADDRESS_CHAINED : (end ? TDES1_END_RING : 0);
    HEGEL_ASSERT (d.des0 == 0, "release left des0 = %08x", d.des0);
    HEGEL_ASSERT (d.des1 == keep, "release left des1 = %08x, expected %08x", d.des1, keep);
  }
}

static void
rx_init (hegel_testcase *tc)
{
  struct dma_desc d;
  memset (&d, 0, sizeof d);
  bool chain = HEGEL_DRAW_BOOL ();
  u8 mode = chain ? STMMAC_CHAIN_MODE : STMMAC_RING_MODE;
  int end = HEGEL_DRAW_BOOL ();
  int dis_ic = HEGEL_DRAW_BOOL ();
  int bfsize = HEGEL_DRAW_INT (1, BUF_SIZE_16KiB);

  ndesc_init_rx_desc (&d, dis_ic, mode, end, bfsize);
  note_desc (tc, "rx init", &d);
  u32 b1 = FIELD_GET (RDES1_BUFFER1_SIZE_MASK, d.des1);
  u32 b2 = FIELD_GET (RDES1_BUFFER2_SIZE_MASK, d.des1);
  HEGEL_ASSERT (d.des0 & RDES0_OWN, "not owned by DMA");
  HEGEL_ASSERT (!!(d.des1 & RDES1_DISABLE_IC) == !!dis_ic, "DISABLE_IC");
  HEGEL_ASSERT (b1 + b2 <= (u32)bfsize, "advertises %u + %u bytes for a %d-byte buffer",
                b1, b2, bfsize);
  if (chain) {
    HEGEL_ASSERT (d.des1 & RDES1_SECOND_ADDRESS_CHAINED, "chained bit");
    HEGEL_ASSERT (b1 == (u32)min (bfsize, 2047), "chain buffer1 %u for bfsize %d", b1, bfsize);
  } else {
    HEGEL_ASSERT (!!(d.des1 & RDES1_END_RING) == !!end, "END_RING");
    if (bfsize <= 2 * 2047)
      HEGEL_ASSERT (b1 + b2 == (u32)bfsize, "ring advertises %u + %u for bfsize %d",
                    b1, b2, bfsize);
  }
}

static void
rx_ring_buf2_backed (hegel_testcase *tc)
{
  /* The buffer sizes stmmac_set_bfsize() can pick for an MTU that normal
  ** descriptors allow (max_mtu = SKB_MAX_HEAD(...) < 4 KiB). */
  static const int sizes[] = { 1536, BUF_SIZE_2KiB, BUF_SIZE_4KiB };
  int bfsize = sizes[HEGEL_DRAW_INT (0, 2)];
  dma_addr_t buf = (dma_addr_t)HEGEL_DRAW_U64 (1, 0xffffffffu) & ~(dma_addr_t)63;
  hegel_assume (tc, buf != 0);
  struct dma_desc d;
  memset (&d, 0, sizeof d);

  ndesc_init_rx_desc (&d, 0, STMMAC_RING_MODE, 0, bfsize);  /* clear_rx_descriptors */
  ndesc_set_addr (&d, buf);                                 /* init_rx_buffers     */
  note_desc (tc, "refilled", &d);

  u32 b2 = FIELD_GET (RDES1_BUFFER2_SIZE_MASK, d.des1);
  HEGEL_ASSERT (b2 == 0 || d.des3 != 0,
                "bfsize %d: buffer 2 advertised (%u bytes) but RDES3 (buffer 2 address) is 0",
                bfsize, b2);
}

static void
rx_status (hegel_testcase *tc)
{
  struct dma_desc d;
  struct stmmac_extra_stats x, before;
  d.des0 = (u32)HEGEL_DRAW_U64 (0, UINT32_MAX);
  d.des1 = (u32)HEGEL_DRAW_U64 (0, UINT32_MAX);
  d.des2 = 0;
  d.des3 = 0;
  note_desc (tc, "rx", &d);
  memset (&x, 0, sizeof x);
  before = x;

  int st = ndesc_get_rx_status (&x, &d);
  const unsigned long *a = (const unsigned long *)&before;
  const unsigned long *b = (const unsigned long *)&x;
  size_t moved = 0;
  for (size_t i = 0; i < NSTATS; i++) {
    HEGEL_ASSERT (b[i] - a[i] <= 1, "counter %zu moved by %lu", i, b[i] - a[i]);
    moved += b[i] != a[i];
  }
  if (d.des0 & RDES0_OWN) {
    HEGEL_ASSERT (st == dma_own && moved == 0, "owned: status %d, %zu counters", st, moved);
    return;
  }
  if (!(d.des0 & RDES0_LAST_DESCRIPTOR)) {
    HEGEL_ASSERT (st == (discard_frame | rx_not_ls), "not last: status %d", st);
    return;
  }
  HEGEL_ASSERT (st == good_frame || st == discard_frame, "status %d", st);
  if (d.des0 & (RDES0_ERROR_SUMMARY | RDES0_LENGTH_ERROR | RDES0_MII_ERROR))
    HEGEL_ASSERT (st == discard_frame, "error bits but status %d", st);
}

int
main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (tx_lifecycle, 1000);
  rc |= hegel_run_test_result_n (rx_init, 1000);
  rc |= hegel_run_test_result_n (rx_ring_buf2_backed, 300);
  rc |= hegel_run_test_result_n (rx_status, 1000);
  return rc;
}
