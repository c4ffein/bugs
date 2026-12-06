/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Modified for hegel-c (2026-11-30): userspace stand-in for
 * include/net/mac80211.h and the parts of include/net/cfg80211.h it brings
 * in, reduced to the types, fields and constants net/mac80211/vht.c touches.
 * Every struct keeps the kernel's field names and types but ONLY the fields
 * vht.c reads or writes; layouts are therefore not the kernel's (none of
 * them is an on-wire or ABI layout).  enum values are the kernel's.
 * nl80211 enums come from the kernel's own uapi header, included from the
 * checkout.  WARN_ON / WARN_ON_ONCE still evaluate and return their
 * condition, and fail the hegel test case when it is true.
 *
 * SPDX-FileCopyrightText: 2002-2005, Devicescape Software, Inc.
 * SPDX-FileCopyrightText: 2006-2007 Jiri Benc
 * SPDX-FileCopyrightText: 2006-2010 Johannes Berg
 * SPDX-FileCopyrightText: 2013-2014 Intel Mobile Communications GmbH
 * SPDX-FileCopyrightText: 2015 - 2017 Intel Deutschland GmbH
 * SPDX-FileCopyrightText: 2018 - 2026 Intel Corporation
 * SPDX-FileCopyrightText: 2026 c4ffein (reduction)
 */
#ifndef SHIM_NET_MAC80211_H
#define SHIM_NET_MAC80211_H

#include "hegel_c.h"		/* hegel_fail_with_origin, for WARN_ON */

#include <linux/ieee80211.h>	/* the shim next to this one */
#include <asm/bug.h>		/* tools/include: taken first, overridden below */

/* The kernel's uapi nl80211.h (self-contained: only <linux/types.h>), from
 * -DKERNEL_NL80211_H='"<kernel>/include/uapi/linux/nl80211.h"'. */
#include KERNEL_NL80211_H

/* ---- WARN: evaluate, return the condition, fail the case when it fires -- */

#define SHIM_STR2(x) #x
#define SHIM_STR(x) SHIM_STR2(x)

#undef WARN_ON
#undef WARN_ON_ONCE
#define WARN_ON(condition) ({						\
	int __shim_warn = !!(condition);				\
	if (__shim_warn)						\
		hegel_fail_with_origin("WARN_ON at " __FILE__ ":"	\
				       SHIM_STR(__LINE__),		\
				       "kernel WARN_ON fired: " #condition); \
	__shim_warn;							\
})
#define WARN_ON_ONCE(condition) WARN_ON(condition)

/* ---- RCU: single-threaded userspace, a pointer is a pointer ------------- */

#define rcu_read_lock()		do { } while (0)
#define rcu_read_unlock()	do { } while (0)
#define rcu_dereference(p)	(p)

/* ---- include/net/cfg80211.h --------------------------------------------- */

struct net_device {
	int shim_unused;
};

enum ieee80211_channel_flags {
	IEEE80211_CHAN_DISABLED			= 1 << 0,
	IEEE80211_CHAN_NO_80MHZ			= 1 << 7,
};

struct ieee80211_channel {
	u32 flags;
};

struct ieee80211_sta_ht_cap {
	bool ht_supported;
};

struct ieee80211_sta_vht_cap {
	bool vht_supported;
	u32 cap; /* use IEEE80211_VHT_CAP_ */
	struct ieee80211_vht_mcs_info vht_mcs;
};

struct ieee80211_supported_band {
	struct ieee80211_channel *channels;
	int n_channels;
	struct ieee80211_sta_vht_cap vht_cap;
};

struct cfg80211_chan_def {
	struct ieee80211_channel *chan;
	enum nl80211_chan_width width;
};

struct wiphy {
	struct ieee80211_supported_band *bands[NUM_NL80211_BANDS];
};

enum wiphy_opmode_flag {
	STA_OPMODE_MAX_BW_CHANGED	= 1 << 0,
	STA_OPMODE_SMPS_MODE_CHANGED	= 1 << 1,
	STA_OPMODE_N_SS_CHANGED		= 1 << 2,
};

struct sta_opmode_info {
	u32 changed;
	enum nl80211_smps_mode smps_mode;
	enum nl80211_chan_width bw;
	u8 rx_nss;
};

void cfg80211_sta_opmode_change_notify(struct net_device *dev, const u8 *mac,
				       struct sta_opmode_info *sta_opmode,
				       gfp_t gfp);

/* ---- include/net/mac80211.h --------------------------------------------- */

enum ieee80211_bss_change {
	BSS_CHANGED_MU_GROUPS		= 1<<23,
};

struct ieee80211_mu_group_data {
	u8 membership[WLAN_MEMBERSHIP_LEN];
	u8 position[WLAN_USER_POSITION_LEN];
};

struct ieee80211_chan_req {
	struct cfg80211_chan_def oper;
};

struct ieee80211_bss_conf {
	struct ieee80211_mu_group_data mu_group;
	bool mu_mimo_owner;
	struct ieee80211_chan_req chanreq;
};

struct ieee80211_vif {
	enum nl80211_iftype type;
	struct ieee80211_bss_conf *link_conf[IEEE80211_MLD_MAX_NUM_LINKS];
};

enum ieee80211_sta_rx_bandwidth {
	IEEE80211_STA_RX_BW_20 = 0,
	IEEE80211_STA_RX_BW_40,
	IEEE80211_STA_RX_BW_80,
	IEEE80211_STA_RX_BW_160,
	IEEE80211_STA_RX_BW_320,
};

#define IEEE80211_STA_RX_BW_MAX	IEEE80211_STA_RX_BW_320

struct ieee80211_sta_aggregates {
	u16 max_amsdu_len;
};

struct ieee80211_sta {
	u8 addr[ETH_ALEN];
};

struct ieee80211_link_sta {
	struct ieee80211_sta *sta;

	u8 addr[ETH_ALEN];
	u8 link_id;

	struct ieee80211_sta_ht_cap ht_cap;
	struct ieee80211_sta_vht_cap vht_cap;

	struct ieee80211_sta_aggregates agg;

	u8 rx_nss;
	enum ieee80211_sta_rx_bandwidth bandwidth;
};

enum ieee80211_rate_control_changed {
	IEEE80211_RC_BW_CHANGED		= 1 << 0,
	IEEE80211_RC_SMPS_CHANGED	= 1 << 1,
	IEEE80211_RC_SUPP_RATES_CHANGED	= 1 << 2,
	IEEE80211_RC_NSS_CHANGED	= 1 << 3,
};

enum ieee80211_hw_flags {
	IEEE80211_HW_SUPPORTS_VHT_EXT_NSS_BW,

	/* keep last, obviously */
	NUM_IEEE80211_HW_FLAGS
};

struct ieee80211_hw {
	struct wiphy *wiphy;
	unsigned long flags[1];
};

static inline bool _ieee80211_hw_check(struct ieee80211_hw *hw,
				       enum ieee80211_hw_flags flg)
{
	return (hw->flags[0] >> flg) & 1UL;
}
#define ieee80211_hw_check(hw, flg)	_ieee80211_hw_check(hw, IEEE80211_HW_##flg)

void ieee80211_sta_recalc_aggregates(struct ieee80211_sta *pubsta);

void ieee80211_update_mu_groups(struct ieee80211_vif *vif, unsigned int link_id,
				const u8 *membership, const u8 *position);

#endif /* SHIM_NET_MAC80211_H */
