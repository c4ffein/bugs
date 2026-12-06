/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* lpc_shim.h: userspace stand-ins for the kernel APIs the reproduced lpc_eth
** station-address and multicast-filter helpers call.  The full lpc_eth.c pulls
** in netdevice / phy / mdio / dma / clk / platform, so only the self-contained
** register helpers are reproduced (lpc_repro.c), per brief rule 6.
**
** MMIO is a plain byte buffer (net_base): writel/readl land in it, so the test
** can read back exactly what the driver programmed.  ether_crc is replaceable
** (lpc_crc_of): the test sets the CRC each address hashes to, so the multicast
** bit-extraction and the 32-bit hi/lo split are exercised independently of the
** CRC polynomial. */

#ifndef LPC_SHIM_H
#define LPC_SHIM_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "hegel_c.h"

typedef uint8_t  u8;
typedef uint32_t u32;

/* ---- memory-backed MMIO ---- */
static inline void writel (u32 v, void *addr) { memcpy (addr, &v, 4); }
static inline u32 readl (const void *addr) { u32 v; memcpy (&v, addr, 4); return v; }

/* ---- net_device flags the filter reads ---- */
#define IFF_PROMISC  0x100
#define IFF_ALLMULTI 0x200
#define ETH_ALEN 6

struct netdev_hw_addr { u8 addr[ETH_ALEN]; };
#define LPC_MAX_MC 32
struct netdev_hw_addr_list { struct netdev_hw_addr a[LPC_MAX_MC]; int count; };

struct net_device {
  unsigned int flags;
  u8 dev_addr[ETH_ALEN];
  struct netdev_hw_addr_list mc;
  void *ml_priv;                 /* -> struct netdata_local */
};
#define netdev_priv(ndev) ((struct netdata_local *) ((ndev)->ml_priv))

#define netdev_hw_addr_list_count(l) ((l)->count)
#define netdev_hw_addr_list_for_each(ha, l) \
  for (int _i = 0; _i < (l)->count && ((ha) = &(l)->a[_i], 1); _i++)

/* ---- the driver's private struct, cut to the fields these helpers use ---- */
struct lpc_lock { int held; };
struct netdata_local {
  u8 *net_base;
  struct net_device *ndev;
  struct lpc_lock lock;
};

static inline void spin_lock_irqsave_impl (struct lpc_lock *l) { l->held = 1; }
static inline void spin_unlock_irqrestore_impl (struct lpc_lock *l) { l->held = 0; }
#define spin_lock_irqsave(l, fl)      do { (fl) = 0; spin_lock_irqsave_impl (l); } while (0)
#define spin_unlock_irqrestore(l, fl) do { (void) (fl); spin_unlock_irqrestore_impl (l); } while (0)

#define netdev_dbg(ndev, ...) ((void) (ndev))

/* ---- replaceable ether_crc ---- */
static u32 (*lpc_crc_of) (int len, const u8 *addr);
static inline u32 ether_crc (int length, const unsigned char *data)
{
  return lpc_crc_of (length, data);
}

#endif /* LPC_SHIM_H */
