/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* rtl8192ee TX ring bookkeeping (trx.c): the read/write pointers the
** driver and the hardware share, through the per-queue TXBD_IDX register
** (read pointer in bits 27:16, write pointer in 11:0).
**
** 1. rtl92ee_is_tx_desc_closed(q, index) vs a ring model: the descriptors
**    in flight are [rp, wp) taken circularly; a descriptor is closed (the
**    TX-done ISR may reclaim it) iff it is not in flight.  Checked for every
**    index except index == wp (see 2).  Beacon queue: always closed.
** 2. Same function, index == wp: the answer must not depend on whether the
**    in-flight span wraps past the end of the ring (rotating rp, wp and
**    index together by k slots never changes which slots are in flight).
**    The code answers "closed" for wp > rp and "open" for wp <= rp here.
** 3. rtl92ee_set_desc(HW_DESC_OWN): for a data / management queue, the
**    write pointer advances by one modulo ring->entries and is written, as
**    one 16-bit write, to that queue's own TXBD_IDX register; for the beacon
**    queue the pointers reset and the BD's OWN bit is set.
** 4. rtl92ee_get_available_desc(): with rp, wp < 512, the free space plus
**    the in-flight count is 511 (one slot is always kept empty).
** 5. The six queues that carry traffic map to six distinct TXBD_IDX
**    registers (get_desc_addr_fr_q_idx is injective on them). */
#include "trx_tu.h"

static bool in_flight(u32 i, u32 rp, u32 wp)
{
  if (rp <= wp)
    return rp <= i && i < wp;
  return i >= rp || i < wp;
}

static const u8 data_queues[] = { BK_QUEUE, BE_QUEUE, VI_QUEUE, VO_QUEUE, MGNT_QUEUE,
                                  HIGH_QUEUE };

static void set_rp(u8 q, u32 rp, u32 wp_reg)
{
  u32 v = (rp << 16) | wp_reg;
  memcpy(&rh_mac[get_desc_addr_fr_q_idx(q)], &v, 4);
}

static bool closed_at(struct ieee80211_hw *hw, u8 q, u32 rp, u32 wp, u32 index)
{
  struct rtl_pci *pci = trx_pci(hw);

  set_rp(q, rp, wp);
  pci->tx_ring[q].cur_tx_wp = (u16)wp;
  pci->tx_ring[q].entries = TX_DESC_NUM_92E;
  return rtl92ee_is_tx_desc_closed(hw, q, (u16)index);
}

static void test_closed_vs_model(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = rh_new();
  u8 q = data_queues[hegel_draw_int(tc, 0, (int)ARRAY_SIZE(data_queues) - 1)];
  u32 rp = (u32)hegel_draw_int(tc, 0, TX_DESC_NUM_92E - 1);
  u32 wp = (u32)hegel_draw_int(tc, 0, TX_DESC_NUM_92E - 1);
  u32 index = (u32)hegel_draw_int(tc, 0, TX_DESC_NUM_92E - 1);
  bool got;

  hegel_assume(tc, index != wp);
  got = closed_at(hw, q, rp, wp, index);
  HEGEL_ASSERT(got == !in_flight(index, rp, wp),
               "queue %u rp=%u wp=%u index=%u: closed=%d, ring model says %d", q, rp, wp,
               index, got, !in_flight(index, rp, wp));
  HEGEL_ASSERT(trx_pci(hw)->tx_ring[q].cur_tx_rp == rp, "cur_tx_rp %u not refreshed to %u",
               trx_pci(hw)->tx_ring[q].cur_tx_rp, rp);
  HEGEL_ASSERT(closed_at(hw, BEACON_QUEUE, rp, wp, index), "beacon descriptor not closed");
  rh_free(hw);
}

static void test_closed_rotation_at_wp(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = rh_new();
  u8 q = data_queues[hegel_draw_int(tc, 0, (int)ARRAY_SIZE(data_queues) - 1)];
  u32 n = TX_DESC_NUM_92E;
  u32 rp = (u32)hegel_draw_int(tc, 0, (int)n - 1);
  u32 wp = (u32)hegel_draw_int(tc, 0, (int)n - 1);
  u32 k = (u32)hegel_draw_int(tc, 1, (int)n - 1);
  bool a, b;

  a = closed_at(hw, q, rp, wp, wp);
  b = closed_at(hw, q, (rp + k) % n, (wp + k) % n, (wp + k) % n);
  HEGEL_ASSERT(a == b,
               "index == wp: rp=%u wp=%u -> closed=%d, rotated by %u (rp=%u wp=%u) -> %d",
               rp, wp, a, k, (rp + k) % n, (wp + k) % n, b);
  rh_free(hw);
}

static void test_set_desc_own(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = rh_new();
  struct rtl_pci *pci = trx_pci(hw);
  u8 q = data_queues[hegel_draw_int(tc, 0, (int)ARRAY_SIZE(data_queues) - 1)];
  u16 entries = (u16)(hegel_draw_bool(tc) ? TX_DESC_NUM_92E : RT_TXDESC_NUM);
  u16 wp = (u16)hegel_draw_int(tc, 0, entries - 1);
  __le32 bd[4] = { 0, 0, 0, 0 };
  u8 val = q;
  int i, hits = 0;
  u16 want = (u16)((wp + 1) % entries);

  pci->tx_ring[q].entries = entries;
  pci->tx_ring[q].cur_tx_wp = wp;
  rh_nwlog = 0;
  rtl92ee_set_desc(hw, (u8 *)bd, true, HW_DESC_OWN, &val);
  HEGEL_ASSERT(pci->tx_ring[q].cur_tx_wp == want, "queue %u entries %u: wp %u -> %u, want %u",
               q, entries, wp, pci->tx_ring[q].cur_tx_wp, want);
  for (i = 0; i < rh_nwlog && i < RH_WLOG_MAX; i++) {
    if (rh_wlog[i].addr == get_desc_addr_fr_q_idx(q) && rh_wlog[i].width == 2 &&
        rh_wlog[i].val == want)
      hits++;
  }
  HEGEL_ASSERT(rh_nwlog == 1 && hits == 1,
               "queue %u: %d register writes, %d of them the new wp to its TXBD_IDX 0x%x", q,
               rh_nwlog, hits, get_desc_addr_fr_q_idx(q));

  /* beacon queue */
  pci->tx_ring[BEACON_QUEUE].cur_tx_wp = (u16)hegel_draw_int(tc, 0, 1);
  pci->tx_ring[BEACON_QUEUE].cur_tx_rp = (u16)hegel_draw_int(tc, 0, 1);
  pci->tx_ring[BEACON_QUEUE].entries = 2;
  val = BEACON_QUEUE;
  rtl92ee_set_desc(hw, (u8 *)bd, true, HW_DESC_OWN, &val);
  HEGEL_ASSERT(pci->tx_ring[BEACON_QUEUE].cur_tx_wp == 0 &&
               pci->tx_ring[BEACON_QUEUE].cur_tx_rp == 0, "beacon ring pointers not reset");
  HEGEL_ASSERT(le32_get_bits(bd[0], BIT(31)) == 1, "beacon BD OWN bit not set");
  rh_free(hw);
}

static void test_available_desc(hegel_testcase *tc)
{
  struct ieee80211_hw *hw = rh_new();
  u8 q = data_queues[hegel_draw_int(tc, 0, (int)ARRAY_SIZE(data_queues) - 1)];
  u32 n = TX_DESC_NUM_92E;
  u32 rp = (u32)hegel_draw_int(tc, 0, (int)n - 1);
  u32 wp = (u32)hegel_draw_int(tc, 0, (int)n - 1);
  u32 used = (wp + n - rp) % n;
  u16 avail;

  set_rp(q, rp, wp);
  avail = rtl92ee_get_available_desc(hw, q);
  HEGEL_ASSERT((u32)avail + used == n - 1,
               "rp=%u wp=%u: available %u + in flight %u != %u", rp, wp, avail, used, n - 1);
  rh_free(hw);
}

static void test_queue_registers_distinct(hegel_testcase *tc)
{
  int i = hegel_draw_int(tc, 0, (int)ARRAY_SIZE(data_queues) - 1);
  int j = hegel_draw_int(tc, 0, (int)ARRAY_SIZE(data_queues) - 1);

  hegel_assume(tc, i != j);
  HEGEL_ASSERT(get_desc_addr_fr_q_idx(data_queues[i]) != get_desc_addr_fr_q_idx(data_queues[j]),
               "queues %u and %u share TXBD_IDX register 0x%x", data_queues[i], data_queues[j],
               get_desc_addr_fr_q_idx(data_queues[i]));
}

int main(void)
{
  int rc = 0;

  rc |= hegel_run_test_result_n(test_closed_vs_model, 1000);
  rc |= hegel_run_test_result_n(test_closed_rotation_at_wp, 500);
  rc |= hegel_run_test_result_n(test_set_desc_own, 500);
  rc |= hegel_run_test_result_n(test_available_desc, 500);
  rc |= hegel_run_test_result_n(test_queue_registers_distinct, 100);
  return rc;
}
