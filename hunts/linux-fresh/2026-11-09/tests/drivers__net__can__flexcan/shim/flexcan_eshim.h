/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-in for the kernel headers flexcan-ethtool.c and
** flexcan.h include (<linux/can/dev.h>, <linux/ethtool.h>, <linux/kernel.h>,
** <linux/netdevice.h>, <linux/platform_device.h>, <linux/can/rx-offload.h>).
** Only what those two files touch; written from the kernel's documented
** semantics, not copied.  Used by the test_ethtool_*.c tests only (the
** flexcan-core.c tests have their own shims in shim_core/). */
#ifndef FLEXCAN_ESHIM_H
#define FLEXCAN_ESHIM_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <errno.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef unsigned long long u64;

#define __iomem
#define BIT(nr)          (1UL << (nr))
#define ARRAY_SIZE(a)    (sizeof (a) / sizeof ((a)[0]))
#define ETH_GSTRING_LEN  32

/* string sets, as in uapi linux/ethtool.h */
enum ethtool_stringset {
  ETH_SS_TEST = 0,
  ETH_SS_STATS,
  ETH_SS_PRIV_FLAGS,
  ETH_SS_NTUPLE_FILTERS,
  ETH_SS_FEATURES,
};

struct device { int id; };
struct regmap; struct clk; struct regulator; struct phy; struct imx_sc_ipc;
struct flexcan_regs; struct flexcan_mb;
struct netlink_ext_ack; struct kernel_ethtool_ts_info;

/* net_device: netdev_priv() hands back the driver's private area */
struct net_device {
  int running;              /* what netif_running() reports */
  void *priv_area;
};
static inline void *netdev_priv (const struct net_device *dev) { return dev->priv_area; }
static inline bool netif_running (const struct net_device *dev) { return dev->running != 0; }

static int shim_netdev_infos;
#define netdev_info(dev, ...) ((void) (dev), shim_netdev_infos++)

struct ethtool_ringparam {
  u32 cmd;
  u32 rx_max_pending, rx_mini_max_pending, rx_jumbo_max_pending, tx_max_pending;
  u32 rx_pending, rx_mini_pending, rx_jumbo_pending, tx_pending;
};
struct kernel_ethtool_ringparam { u32 rx_buf_len; };

struct ethtool_ops {
  void (*get_ringparam) (struct net_device *, struct ethtool_ringparam *,
                         struct kernel_ethtool_ringparam *, struct netlink_ext_ack *);
  void (*get_strings) (struct net_device *, u32 stringset, u8 *data);
  u32  (*get_priv_flags) (struct net_device *);
  int  (*set_priv_flags) (struct net_device *, u32);
  int  (*get_sset_count) (struct net_device *, int);
  int  (*get_ts_info) (struct net_device *, struct kernel_ethtool_ts_info *);
};
static inline int ethtool_op_get_ts_info (struct net_device *dev,
                                          struct kernel_ethtool_ts_info *info)
{
  (void) dev; (void) info;
  return 0;
}

/* CAN framework pieces flexcan.h embeds by value */
struct can_priv { int state; };
struct can_rx_offload {
  struct net_device *dev;
  unsigned int mb_first;
  unsigned int mb_last;
};

#endif /* FLEXCAN_ESHIM_H */
