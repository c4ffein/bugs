/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Stand-in for <linux/netdevice.h>: a net_device with only the fields the
** stmmac files under test read (base_addr, running, the TC:queue map, the
** private pointer). */
#ifndef KSHIM_LINUX_NETDEVICE_H
#define KSHIM_LINUX_NETDEVICE_H
#include <kshim.h>

#define TC_MAX_QUEUE 16

struct netdev_tc_txq {
  union {
    struct {
      u16 count;
      u16 offset;
    };
    u32 combined;
  };
};

struct net_device {
  unsigned long base_addr;
  int running;
  int num_tc;
  struct netdev_tc_txq tc_to_txq[TC_MAX_QUEUE];
  void *priv;
};

static inline bool netif_running (const struct net_device *dev) { return dev->running; }
static inline void *netdev_priv (const struct net_device *dev) { return dev->priv; }
static inline int netdev_get_num_tc (struct net_device *dev) { return dev->num_tc; }

enum pkt_hash_types {
  PKT_HASH_TYPE_NONE,
  PKT_HASH_TYPE_L2,
  PKT_HASH_TYPE_L3,
  PKT_HASH_TYPE_L4,
};

static inline void __vlan_hwaccel_put_tag (struct sk_buff *skb, __be16 proto, u16 vid)
{
  (void)skb; (void)proto; (void)vid;
}
#endif
