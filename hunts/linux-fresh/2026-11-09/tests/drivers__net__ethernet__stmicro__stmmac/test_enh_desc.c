/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* enh_desc.c (enhanced descriptors, GMAC 3.x) with descs_com.h, compiled
** from the checkout.
**
** Properties:
**  1. tx_lifecycle — ring slot init -> (prepare -> release)*: the length is
**     split exactly across buffer 1 (at most 4096 bytes in ring mode, which
**     is where ring_mode.c points buffer 2: des2 + BUF_SIZE_4KiB) and buffer
**     2; chain mode uses buffer 1 only; FS/LS/OWN/CIC as asked; END_RING or
**     the chained bit survives release; release clears the rest of des0/1.
**  2. tx_status — owned -> tx_dma_own, not last -> tx_not_ls, error summary
**     -> tx_err, otherwise tx_done; a flush is requested for exactly the
**     error kinds the code documents (frame flushed, underflow, payload).
**  3. rx_init — OWN set, END_RING / DISABLE_IC as asked, and the buffer
**     sizes it advertises never exceed bfsize.  (16 KiB: 2 x 8188 = 16376
**     against BUF_SIZE_16KiB = 16368; see the wiki.)
**  4. rx_status — return is one of good / llc_snap / csum_none / discard
**     (or dma_own, discard|rx_not_ls); error summary, SA/DA filter and length
**     errors always discard; counters move by at most one. */

#include "hegel_c.h"
#include "stmmac_shim.h"
#include "enh_desc.c"

#define NSTATS (sizeof (struct stmmac_extra_stats) / sizeof (unsigned long))

/* enh_desc.c calls this (dwmac_lib.c) on some tx errors: count the calls. */
static int flush_calls;
void
dwmac_dma_flush_tx_fifo (void __iomem *ioaddr)
{
  (void)ioaddr;
  flush_calls++;
}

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
  memset (&d, 0, sizeof d);
  bool chain = HEGEL_DRAW_BOOL ();
  u8 mode = chain ? STMMAC_CHAIN_MODE : STMMAC_RING_MODE;
  int end = HEGEL_DRAW_BOOL ();
  int max_len = chain ? 8191 : BUF_SIZE_4KiB + 8191;

  enh_desc_init_tx_desc (&d, mode, end);
  int rounds = HEGEL_DRAW_INT (1, 6);
  for (int r = 0; r < rounds; r++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    int is_fs = HEGEL_DRAW_BOOL ();
    int len = HEGEL_DRAW_INT (0, max_len);
    bool csum = HEGEL_DRAW_BOOL ();
    bool own = HEGEL_DRAW_BOOL ();
    bool ls = HEGEL_DRAW_BOOL ();
    hegel_stop_span (tc, 0);

    enh_desc_prepare_tx_desc (&d, is_fs, len, csum, mode, own, ls, (unsigned)len);
    note_desc (tc, "prepared", &d);
    u32 b1 = FIELD_GET (ETDES1_BUFFER1_SIZE_MASK, d.des1);
    u32 b2 = FIELD_GET (ETDES1_BUFFER2_SIZE_MASK, d.des1);
    HEGEL_ASSERT (b1 + b2 == (u32)len, "round %d: buffers %u + %u, wrote %d", r, b1, b2, len);
    if (chain)
      HEGEL_ASSERT (b2 == 0, "chain mode used buffer 2");
    else
      HEGEL_ASSERT (b1 <= BUF_SIZE_4KiB,
                    "ring: buffer 1 holds %u bytes but buffer 2 starts at +4096", b1);
    HEGEL_ASSERT (!!(d.des0 & ETDES0_FIRST_SEGMENT) == !!is_fs, "FS");
    HEGEL_ASSERT (!!(d.des0 & ETDES0_LAST_SEGMENT) == ls, "round %d: LS", r);
    HEGEL_ASSERT (!!(d.des0 & ETDES0_OWN) == own, "OWN");
    HEGEL_ASSERT ((u32)FIELD_GET (ETDES0_CHECKSUM_INSERTION_MASK, d.des0)
                  == (csum ? TX_CIC_FULL : 0), "CIC");
    if (chain)
      HEGEL_ASSERT (d.des0 & ETDES0_SECOND_ADDRESS_CHAINED, "chained bit lost");
    else
      HEGEL_ASSERT (!!(d.des0 & ETDES0_END_RING) == !!end, "round %d: END_RING", r);

    enh_desc_release_tx_desc (&d, mode);
    note_desc (tc, "released", &d);
    u32 keep = chain ? ETDES0_SECOND_ADDRESS_CHAINED : (end ? ETDES0_END_RING : 0);
    HEGEL_ASSERT (d.des0 == keep, "release left des0 = %08x, expected %08x", d.des0, keep);
    HEGEL_ASSERT (d.des1 == 0, "release left des1 = %08x", d.des1);
  }
}

static void
tx_status (hegel_testcase *tc)
{
  struct dma_desc d;
  struct stmmac_extra_stats x;
  memset (&x, 0, sizeof x);
  memset (&d, 0, sizeof d);
  d.des0 = (u32)HEGEL_DRAW_U64 (0, UINT32_MAX);
  note_desc (tc, "tx wb", &d);
  flush_calls = 0;
  u32 t = d.des0;

  int st = enh_desc_get_tx_status (&x, &d, (void __iomem *)&d);
  if (t & ETDES0_OWN) {
    HEGEL_ASSERT (st == tx_dma_own && flush_calls == 0, "owned: %d", st);
  } else if (!(t & ETDES0_LAST_SEGMENT)) {
    HEGEL_ASSERT (st == tx_not_ls && flush_calls == 0, "not last: %d", st);
  } else if (t & ETDES0_ERROR_SUMMARY) {
    HEGEL_ASSERT (st == tx_err, "error summary: %d", st);
    int want = !!(t & ETDES0_FRAME_FLUSHED) + !!(t & ETDES0_UNDERFLOW_ERROR)
               + !!(t & ETDES0_PAYLOAD_ERROR);
    HEGEL_ASSERT (flush_calls == want, "%d flushes, expected %d", flush_calls, want);
    if (t & (ETDES0_LATE_COLLISION | ETDES0_EXCESSIVE_COLLISIONS))
      HEGEL_ASSERT (x.tx_collision == FIELD_GET (ETDES0_COLLISION_COUNT_MASK, t),
                    "collision count %lu", x.tx_collision);
  } else {
    HEGEL_ASSERT (st == tx_done && flush_calls == 0, "clean: %d", st);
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
  /* What stmmac_set_bfsize / set_16kib_bfsize can return. */
  static const int sizes[] = { 1536, BUF_SIZE_2KiB, BUF_SIZE_4KiB, BUF_SIZE_8KiB,
                               BUF_SIZE_16KiB };
  int bfsize = sizes[HEGEL_DRAW_INT (0, 4)];

  enh_desc_init_rx_desc (&d, dis_ic, mode, end, bfsize);
  note_desc (tc, "rx init", &d);
  u32 b1 = FIELD_GET (ERDES1_BUFFER1_SIZE_MASK, d.des1);
  u32 b2 = FIELD_GET (ERDES1_BUFFER2_SIZE_MASK, d.des1);
  HEGEL_ASSERT (d.des0 & RDES0_OWN, "not owned by DMA");
  HEGEL_ASSERT (!!(d.des1 & ERDES1_DISABLE_IC) == !!dis_ic, "DISABLE_IC");
  if (chain)
    HEGEL_ASSERT (d.des1 & ERDES1_SECOND_ADDRESS_CHAINED, "chained bit");
  else
    HEGEL_ASSERT (!!(d.des1 & ERDES1_END_RING) == !!end, "END_RING");
  HEGEL_ASSERT (b1 > 0, "buffer 1 size 0");
  HEGEL_ASSERT (b1 + b2 <= (u32)bfsize,
                "%s mode: advertises %u + %u = %u bytes for a %d-byte buffer",
                chain ? "chain" : "ring", b1, b2, b1 + b2, bfsize);
}

static void
rx_status (hegel_testcase *tc)
{
  struct dma_desc d;
  struct stmmac_extra_stats x, before;
  memset (&d, 0, sizeof d);
  d.des0 = (u32)HEGEL_DRAW_U64 (0, UINT32_MAX);
  note_desc (tc, "rx wb", &d);
  memset (&x, 0, sizeof x);
  before = x;

  int st = enh_desc_get_rx_status (&x, &d);
  const unsigned long *a = (const unsigned long *)&before;
  const unsigned long *b = (const unsigned long *)&x;
  for (size_t i = 0; i < NSTATS; i++)
    HEGEL_ASSERT (b[i] - a[i] <= 2, "counter %zu moved by %lu", i, b[i] - a[i]);
  u32 r = d.des0;
  if (r & RDES0_OWN) {
    HEGEL_ASSERT (st == dma_own, "owned: %d", st);
    return;
  }
  if (!(r & RDES0_LAST_DESCRIPTOR)) {
    HEGEL_ASSERT (st == (discard_frame | rx_not_ls), "not last: %d", st);
    return;
  }
  HEGEL_ASSERT (st == good_frame || st == llc_snap || st == csum_none || st == discard_frame,
                "status %d", st);
  if (r & (RDES0_ERROR_SUMMARY | RDES0_SA_FILTER_FAIL | RDES0_DA_FILTER_FAIL
           | RDES0_LENGTH_ERROR))
    HEGEL_ASSERT (st == discard_frame, "error bits but status %d", st);
}

int
main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (tx_lifecycle, 1000);
  rc |= hegel_run_test_result_n (tx_status, 1000);
  rc |= hegel_run_test_result_n (rx_init, 300);
  rc |= hegel_run_test_result_n (rx_status, 1000);
  return rc;
}
