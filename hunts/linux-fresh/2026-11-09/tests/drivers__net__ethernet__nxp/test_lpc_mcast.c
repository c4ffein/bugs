/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* lpc_eth_set_multicast_list (nxp lpc_eth.c): programs the RX filter control
** register and the 64-bit multicast hash filter from the interface flags and
** the multicast address list.  ether_crc is replaced by a per-address value
** the test draws, so the properties exercise the driver's own bit handling,
** not the CRC polynomial:
**  - the station-address registers hold ndev->dev_addr (the function sets it);
**  - RX filter control = ACCEPTUBROADCAST|ACCEPTPERFECT, plus
**    ACCEPTUNICAST|ACCEPTUMULTICAST under IFF_PROMISC, plus ACCEPTUMULTICAST
**    under IFF_ALLMULTI, plus ACCEPTUMULTICASTHASH when the mc list is
**    non-empty;
**  - the hash filter has bit h set (in HASHFILTERL for h<32, HASHFILTERH for
**    h>=32, h = (crc>>23)&0x3F) for exactly the set of h over all mc
**    addresses.  A correct filter accepts every programmed multicast address,
**    so a missing hash bit (dropped multicast) or a wrong hi/lo split is a
**    correctness bug. */

#include "lpc_harness.h"

static void test_mcast (hegel_testcase *tc)
{
  struct lpc_harness h;
  int nmc, i, promisc, allmulti;
  u32 hashlo = 0, hashhi = 0, expect_ctrl;
  char note[96];

  lpc_setup (&h);
  lpc_crc_reset ();

  for (i = 0; i < ETH_ALEN; i++)
    h.ndev.dev_addr[i] = (u8) hegel_draw_int (tc, 0, 255);
  promisc = hegel_draw_bool (tc);
  allmulti = hegel_draw_bool (tc);
  h.ndev.flags = (promisc ? IFF_PROMISC : 0) | (allmulti ? IFF_ALLMULTI : 0);

  nmc = hegel_draw_int (tc, 0, LPC_MAX_MC);
  h.ndev.mc.count = nmc;
  for (i = 0; i < nmc; i++) {
    int b;
    u32 crc;
    for (b = 0; b < ETH_ALEN; b++)
      h.ndev.mc.a[i].addr[b] = (u8) hegel_draw_int (tc, 0, 255);
    h.ndev.mc.a[i].addr[0] |= 0x01;             /* multicast bit, like real addrs */
    crc = (u32) hegel_draw_u64 (tc, 0, 0xffffffffULL);
    lpc_crc_set (h.ndev.mc.a[i].addr, crc);
  }
  snprintf (note, sizeof note, "%d mc addrs, promisc=%d allmulti=%d", nmc, promisc, allmulti);
  hegel_note (tc, note);

  /* model hash from the same per-address crc (lpc_crc_lookup) */
  for (i = 0; i < nmc; i++) {
    u32 hv = (lpc_crc_lookup (6, h.ndev.mc.a[i].addr) >> 23) & 0x3F;
    if (hv >= 32)
      hashhi |= 1u << (hv - 32);
    else
      hashlo |= 1u << hv;
  }
  expect_ctrl = LPC_RXFLTRW_ACCEPTUBROADCAST | LPC_RXFLTRW_ACCEPTPERFECT;
  if (promisc)
    expect_ctrl |= LPC_RXFLTRW_ACCEPTUNICAST | LPC_RXFLTRW_ACCEPTUMULTICAST;
  if (allmulti)
    expect_ctrl |= LPC_RXFLTRW_ACCEPTUMULTICAST;
  if (nmc)
    expect_ctrl |= LPC_RXFLTRW_ACCEPTUMULTICASTHASH;

  lpc_eth_set_multicast_list (&h.ndev);

  HEGEL_ASSERT (lpc_reg (&h, LPC_SA2) == ((u32) h.ndev.dev_addr[0] | (u32) h.ndev.dev_addr[1] << 8)
                && lpc_reg (&h, LPC_SA1) == ((u32) h.ndev.dev_addr[2] | (u32) h.ndev.dev_addr[3] << 8)
                && lpc_reg (&h, LPC_SA0) == ((u32) h.ndev.dev_addr[4] | (u32) h.ndev.dev_addr[5] << 8),
                "station address registers do not hold dev_addr");
  HEGEL_ASSERT (lpc_reg (&h, LPC_RXFILTER_CTRL) == expect_ctrl,
                "RX filter ctrl = 0x%02x, expected 0x%02x", lpc_reg (&h, LPC_RXFILTER_CTRL),
                expect_ctrl);
  HEGEL_ASSERT (lpc_reg (&h, LPC_HASHFILTERL) == hashlo,
                "hash filter low = 0x%08x, expected 0x%08x", lpc_reg (&h, LPC_HASHFILTERL), hashlo);
  HEGEL_ASSERT (lpc_reg (&h, LPC_HASHFILTERH) == hashhi,
                "hash filter high = 0x%08x, expected 0x%08x", lpc_reg (&h, LPC_HASHFILTERH), hashhi);

  /* every programmed multicast address must have its hash bit set */
  for (i = 0; i < nmc; i++) {
    u32 hv = (lpc_crc_lookup (6, h.ndev.mc.a[i].addr) >> 23) & 0x3F;
    u32 reg = hv >= 32 ? lpc_reg (&h, LPC_HASHFILTERH) : lpc_reg (&h, LPC_HASHFILTERL);
    u32 bit = hv >= 32 ? (1u << (hv - 32)) : (1u << hv);
    HEGEL_ASSERT (reg & bit, "mc address %d (hash %u) not accepted by the hash filter", i, hv);
  }
}

int main (void)
{
  hegel_run_test_n (test_mcast, 2000);
  return 0;
}
