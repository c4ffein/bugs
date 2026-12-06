/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

#ifndef LPC_HARNESS_H
#define LPC_HARNESS_H

#include "lpc_repro.c"

#define LPC_MMIO 0x400
#define LPC_SA0  0x040
#define LPC_SA1  0x044
#define LPC_SA2  0x048
#define LPC_RXFILTER_CTRL 0x200
#define LPC_HASHFILTERL   0x210
#define LPC_HASHFILTERH   0x214

struct lpc_harness {
  u8 mmio[LPC_MMIO];
  struct netdata_local pldat;
  struct net_device ndev;
};

static void lpc_setup (struct lpc_harness *h)
{
  memset (h, 0, sizeof *h);
  h->pldat.net_base = h->mmio;
  h->pldat.ndev = &h->ndev;
  h->ndev.ml_priv = &h->pldat;
}

static u32 lpc_reg (const struct lpc_harness *h, unsigned int off)
{
  return readl (h->mmio + off);
}

/* ---- controllable ether_crc: a per-address lookup the test fills ---- */
#define LPC_CRC_TBL 64
static struct { u8 addr[ETH_ALEN]; u32 crc; } lpc_crc_tbl[LPC_CRC_TBL];
static int lpc_crc_n;

static u32 lpc_crc_lookup (int len, const u8 *addr)
{
  int i;
  (void) len;
  for (i = 0; i < lpc_crc_n; i++)
    if (memcmp (lpc_crc_tbl[i].addr, addr, ETH_ALEN) == 0)
      return lpc_crc_tbl[i].crc;
  return 0;
}

static void lpc_crc_reset (void)
{
  lpc_crc_n = 0;
  lpc_crc_of = lpc_crc_lookup;
}

static void lpc_crc_set (const u8 *addr, u32 crc)
{
  int i;
  for (i = 0; i < lpc_crc_n; i++)
    if (memcmp (lpc_crc_tbl[i].addr, addr, ETH_ALEN) == 0) {
      lpc_crc_tbl[i].crc = crc;   /* same address -> same crc (consistent) */
      return;
    }
  if (lpc_crc_n < LPC_CRC_TBL) {
    memcpy (lpc_crc_tbl[lpc_crc_n].addr, addr, ETH_ALEN);
    lpc_crc_tbl[lpc_crc_n].crc = crc;
    lpc_crc_n++;
  }
}

#endif /* LPC_HARNESS_H */
