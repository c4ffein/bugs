/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Modified for hegel-c (2026-11-30): userspace stand-in for
 * net/mac80211/ieee80211_i.h, net/mac80211/sta_info.h, net/mac80211/rate.h
 * and net/mac80211/debug.h, reduced to what net/mac80211/vht.c uses.
 * common.h defines IEEE80211_I_H and IEEE80211_RATE_H before including
 * vht.c, so the real headers of those names (found first, next to vht.c)
 * expand to nothing and these declarations stand in for them.
 * Structs keep the kernel's field names and types but only the fields
 * vht.c touches.  Flag words are plain unsigned longs tested by shift
 * (the kernel uses test_bit on the same words).
 *
 * SPDX-FileCopyrightText: 2002-2005, Instant802 Networks, Inc.
 * SPDX-FileCopyrightText: 2005, Devicescape Software, Inc.
 * SPDX-FileCopyrightText: 2006-2007 Jiri Benc
 * SPDX-FileCopyrightText: 2007-2010 Johannes Berg
 * SPDX-FileCopyrightText: 2013-2015 Intel Mobile Communications GmbH
 * SPDX-FileCopyrightText: 2015-2017 Intel Deutschland GmbH
 * SPDX-FileCopyrightText: 2018-2026 Intel Corporation
 * SPDX-FileCopyrightText: 2026 c4ffein (reduction)
 */
#ifndef SHIM_VHT_INTERNAL_H
#define SHIM_VHT_INTERNAL_H

#include <net/mac80211.h>

struct ieee80211_sub_if_data;
struct sta_info;

/* ---- net/mac80211/sta_info.h -------------------------------------------- */

enum ieee80211_sta_info_flags {
	WLAN_STA_TDLS_PEER,
};

struct link_sta_info {
	u8 addr[ETH_ALEN];
	u8 link_id;

	u8 op_mode_nss, capa_nss;

	struct sta_info *sta;

	enum ieee80211_sta_rx_bandwidth op_mode_bw;

	struct ieee80211_link_sta *pub;
};

struct sta_info {
	u8 addr[ETH_ALEN];
	struct ieee80211_sub_if_data *sdata;

	unsigned long _flags;

	/* keep last! */
	struct ieee80211_sta sta;
};

static inline int test_sta_flag(struct sta_info *sta,
				enum ieee80211_sta_info_flags flag)
{
	return (sta->_flags >> flag) & 1UL;
}

enum ieee80211_sta_bw_direction {
	IEEE80211_STA_BW_RX_FROM_STA,
	IEEE80211_STA_BW_TX_TO_STA,
};

enum ieee80211_sta_rx_bandwidth
ieee80211_sta_current_bw(struct link_sta_info *link_sta,
			 struct cfg80211_chan_def *chandef,
			 enum ieee80211_sta_bw_direction direction);

/* ---- net/mac80211/ieee80211_i.h ----------------------------------------- */

struct ieee80211_local {
	struct ieee80211_hw hw;
};

struct ieee80211_link_data {
	struct ieee80211_sub_if_data *sdata;
	unsigned int link_id;

	struct ieee80211_bss_conf *conf;
};

struct ieee80211_if_managed {
	struct ieee80211_vht_cap vht_capa; /* configured VHT overrides */
	struct ieee80211_vht_cap vht_capa_mask; /* Valid parts of vht_capa */
};

struct ieee80211_sub_if_data {
	struct net_device *dev;
	struct ieee80211_local *local;

	char name[16];

	struct ieee80211_link_data *link[IEEE80211_MLD_MAX_NUM_LINKS];

	union {
		struct ieee80211_if_managed mgd;
	} u;

	struct ieee80211_vif vif;
};

#define sdata_dereference(p, sdata) (p)

void ieee80211_link_info_change_notify(struct ieee80211_sub_if_data *sdata,
				       struct ieee80211_link_data *link,
				       u64 changed);
void ieee80211_recalc_min_chandef(struct ieee80211_sub_if_data *sdata,
				  int link_id);
enum nl80211_chan_width
ieee80211_sta_rx_bw_to_chan_width(enum ieee80211_sta_rx_bandwidth bw);

void
ieee80211_vht_cap_ie_to_sta_vht_cap(struct ieee80211_sub_if_data *sdata,
				    struct ieee80211_supported_band *sband,
				    const struct ieee80211_sta_vht_cap *own_vht_cap,
				    const struct ieee80211_vht_cap *vht_cap_ie,
				    const struct ieee80211_vht_cap *vht_cap_ie2,
				    struct link_sta_info *link_sta);
void ieee80211_process_mu_groups(struct ieee80211_sub_if_data *sdata,
				 struct ieee80211_link_data *link,
				 struct ieee80211_mgmt *mgmt);
u32 __ieee80211_vht_handle_opmode(struct ieee80211_sub_if_data *sdata,
				  struct link_sta_info *link_sta,
				  u8 opmode, enum nl80211_band band);
void ieee80211_vht_handle_opmode(struct ieee80211_sub_if_data *sdata,
				 struct link_sta_info *link_sta,
				 u8 opmode, enum nl80211_band band);
void ieee80211_apply_vhtcap_overrides(struct ieee80211_sub_if_data *sdata,
				      struct ieee80211_sta_vht_cap *vht_cap);
void ieee80211_get_vht_mask_from_cap(__le16 vht_cap,
				     u16 vht_mask[NL80211_VHT_NSS_MAX]);

/* ---- net/mac80211/rate.h ------------------------------------------------ */

void rate_control_rate_update(struct ieee80211_local *local,
			      struct ieee80211_supported_band *sband,
			      struct link_sta_info *link_sta,
			      u32 changed);

/* ---- net/mac80211/debug.h ----------------------------------------------- */

/* Log calls print nothing (the kernel formats use %pM) but still evaluate
 * their arguments, so a bad pointer in a log call is still dereferenced. */
static inline void shim_log_sink(struct ieee80211_sub_if_data *sdata,
				 const char *fmt, ...)
{
	(void)sdata;
	(void)fmt;
}
#define sdata_info(sdata, fmt, ...) shim_log_sink(sdata, fmt, ##__VA_ARGS__)
#define sdata_dbg(sdata, fmt, ...)  shim_log_sink(sdata, fmt, ##__VA_ARGS__)

#endif /* SHIM_VHT_INTERNAL_H */
