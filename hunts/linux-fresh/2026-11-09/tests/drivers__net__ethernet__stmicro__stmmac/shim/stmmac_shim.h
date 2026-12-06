/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* stmmac_shim.h — stand-in for the driver's own common.h and stmmac.h.
**
** Those two headers pull in most of the networking stack (phylink, page
** pool, XDP, net_device internals).  Instead, this header defines their
** include guards, so a kernel .c that includes them gets nothing from them,
** and supplies what the .c files under test actually use:
**   - the REAL descs.h and hwif.h (descriptor bit layouts and the ops
**     structs, exactly upstream's; found through -I$(STMMAC_DIR)),
**   - the REAL include/linux/stmmac.h (through shim/linux/stmmac.h),
**   - our own minimal mac_device_info / stmmac_priv / stmmac_extra_stats
**     holding only the members the tested files touch (layout is ours; the
**     kernel code only names members),
**   - the few constants from common.h the tested code uses, same values.
**
** Include it before the kernel .c file. */

#ifndef STMMAC_SHIM_H
#define STMMAC_SHIM_H

#include <kshim.h>
#include <linux/netdevice.h>
#include <linux/stmmac.h>
#include <linux/ptp_clock_kernel.h>

/* Swallow the driver's heavy headers. */
#define __COMMON_H__
#define __STMMAC_H__
#define __MMC_H__

#define STMMAC_VLAN_TAG_USED

#include "descs.h"
#include "hwif.h"

/* ---- from common.h (same names and values) ---- */
#define STMMAC_CHAIN_MODE 0x1
#define STMMAC_RING_MODE  0x2

#define BUF_SIZE_16KiB 16368
#define BUF_SIZE_8KiB  8188
#define BUF_SIZE_4KiB  4096
#define BUF_SIZE_2KiB  2048

#define FPE_EVENT_UNKNOWN 0
#define FPE_EVENT_TRSP    BIT(0)
#define FPE_EVENT_TVER    BIT(1)
#define FPE_EVENT_RRSP    BIT(2)
#define FPE_EVENT_RVER    BIT(3)

enum rx_frame_status {
  good_frame = 0x0,
  discard_frame = 0x1,
  csum_none = 0x2,
  llc_snap = 0x4,
  dma_own = 0x8,
  rx_not_ls = 0x10,
};

enum tx_frame_status {
  tx_done = 0x0,
  tx_not_ls = 0x1,
  tx_err = 0x2,
  tx_dma_own = 0x4,
  tx_err_bump_tc = 0x8,
};

static inline bool dwmac_is_xmac (enum dwmac_core_type core_type)
{
  return core_type == DWMAC_CORE_GMAC4 || core_type == DWMAC_CORE_XGMAC;
}

void dwmac_dma_flush_tx_fifo (void __iomem *ioaddr);

/* Every counter the tested files bump, as unsigned long like upstream. */
struct stmmac_extra_stats {
  unsigned long tx_underflow, tx_carrier, tx_losscarrier, tx_heartbeat;
  unsigned long tx_deferred, tx_vlan, tx_jabber, tx_frame_flushed;
  unsigned long tx_payload_error, tx_ip_header_error, tx_collision;
  unsigned long rx_desc, sa_filter_fail, overflow_error, ipc_csum_error;
  unsigned long rx_collision, rx_crc_errors, dribbling_bit, rx_length;
  unsigned long rx_mii, rx_multicast, rx_gmac_overflow, rx_watchdog;
  unsigned long da_rx_filter_fail, sa_rx_filter_fail, rx_missed_cntr;
  unsigned long rx_overflow_cntr, rx_vlan;
  unsigned long ip_hdr_err, ip_payload_err, ip_csum_bypassed;
  unsigned long ipv4_pkt_rcvd, ipv6_pkt_rcvd;
  unsigned long no_ptp_rx_msg_type_ext, ptp_rx_msg_type_sync;
  unsigned long ptp_rx_msg_type_follow_up, ptp_rx_msg_type_delay_req;
  unsigned long ptp_rx_msg_type_delay_resp, ptp_rx_msg_type_pdelay_req;
  unsigned long ptp_rx_msg_type_pdelay_resp, ptp_rx_msg_type_pdelay_follow_up;
  unsigned long ptp_rx_msg_type_announce, ptp_rx_msg_type_management;
  unsigned long ptp_rx_msg_pkt_reserved_type, ptp_frame_type, ptp_ver;
  unsigned long timestamp_dropped, av_pkt_rcvd, av_tagged_pkt_rcvd;
  unsigned long vlan_tag_priority_val, l3_filter_match, l4_filter_match;
  unsigned long l3_l4_filter_no_match, vlan_tag;
  unsigned long mtl_est_cgce, mtl_est_hlbs, mtl_est_hlbf;
  unsigned long mtl_est_btre, mtl_est_btrlm;
  unsigned long max_sdu_txq_drop[MTL_MAX_TX_QUEUES];
  unsigned long mtl_est_txq_hlbs[MTL_MAX_TX_QUEUES];
  unsigned long mtl_est_txq_hlbf[MTL_MAX_TX_QUEUES];
};

struct mac_device_info {
  const struct stmmac_ops *mac;
  const struct stmmac_desc_ops *desc;
  const struct stmmac_dma_ops *dma;
  const struct stmmac_mode_ops *mode;
  const struct stmmac_hwtimestamp *ptp;
  const struct stmmac_tc_ops *tc;
  const struct stmmac_mmc_ops *mmc;
  const struct stmmac_est_ops *est;
  const struct stmmac_vlan_ops *vlan;
  void __iomem *pcsr;
  unsigned int num_vlan;
  u32 vlan_filter[32];
  bool hw_vlan_en;
  spinlock_t irq_ctrl_lock;
};

/* ---- from stmmac.h ---- */
#define EST_GCL 1024
struct stmmac_est {
  int enable;
  u32 btr_reserve[2];
  u32 btr_offset[2];
  u32 btr[2];
  u32 ctr[2];
  u32 ter;
  u32 gcl_unaligned[EST_GCL];
  u32 gcl[EST_GCL];
  u32 gcl_size;
  u32 max_sdu[MTL_MAX_TX_QUEUES];
  u32 pclass;
};

/* ---- ethtool MAC-merge verification (stand-in for linux/ethtool.h) ---- */
enum ethtool_mpacket {
  ETHTOOL_MPACKET_VERIFY,
  ETHTOOL_MPACKET_RESPONSE,
};
enum ethtool_mmsv_event {
  ETHTOOL_MMSV_LP_SENT_VERIFY_MPACKET,
  ETHTOOL_MMSV_LD_SENT_VERIFY_MPACKET,
  ETHTOOL_MMSV_LP_SENT_RESPONSE_MPACKET,
};
struct ethtool_mmsv;
struct ethtool_mmsv_ops {
  void (*configure_tx) (struct ethtool_mmsv *mmsv, bool tx_enable);
  void (*configure_pmac) (struct ethtool_mmsv *mmsv, bool pmac_enable);
  void (*send_mpacket) (struct ethtool_mmsv *mmsv, enum ethtool_mpacket mpacket);
};
struct ethtool_mmsv {
  const struct ethtool_mmsv_ops *ops;
  struct net_device *dev;
};
/* Events the driver reports, as a bit set (bit = enum value). */
static unsigned long kshim_mmsv_events;
static inline void ethtool_mmsv_event_handle (struct ethtool_mmsv *mmsv,
                                              enum ethtool_mmsv_event event)
{
  (void)mmsv;
  kshim_mmsv_events |= 1UL << event;
}
static inline void ethtool_mmsv_init (struct ethtool_mmsv *mmsv, struct net_device *dev,
                                      const struct ethtool_mmsv_ops *ops)
{
  mmsv->dev = dev;
  mmsv->ops = ops;
}

struct stmmac_fpe_cfg {
  struct ethtool_mmsv mmsv;
  const struct stmmac_fpe_reg *reg;
  u32 fpe_csr;
};

struct dma_features {
  unsigned int fpesel;
  unsigned int estsel;
  unsigned int estwid;
  unsigned int estdep;
};

struct stmmac_tc_qdisc_shim {
  u32 algo;
};

struct stmmac_priv {
  struct net_device *dev;
  struct device *device;
  struct mac_device_info *hw;
  struct plat_stmmacenet_data *plat;
  void __iomem *ioaddr;
  void __iomem *ptpaddr;
  void __iomem *estaddr;
  struct dma_features dma_cap;
  struct stmmac_fpe_cfg fpe_cfg;
  struct stmmac_tc_qdisc_shim xmit_qdisc;
  struct stmmac_est *est;
  struct mutex est_lock;
  rwlock_t ptp_lock;
  struct ptp_clock_info ptp_clock_ops;
  struct ptp_clock *ptp_clock;
  int ptp_enabled;
  wait_queue_head_t tstamp_busy_wait;
  struct stmmac_extra_stats xstats;
};

struct timespec64 stmmac_calc_tas_basetime (ktime_t old_base_time,
                                            ktime_t current_time,
                                            u64 cycle_time);

#endif /* STMMAC_SHIM_H */
