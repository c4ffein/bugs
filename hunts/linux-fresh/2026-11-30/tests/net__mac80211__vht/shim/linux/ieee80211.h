/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Modified for hegel-c (2026-11-30): userspace stand-in for
 * include/linux/ieee80211.h, reduced to what net/mac80211/vht.c uses.
 * The VHT definitions themselves are NOT reproduced here: the kernel's own
 * include/linux/ieee80211-vht.h is included from the checkout at the end.
 * struct ieee80211_mgmt keeps the real field order and packing up to and
 * including u.action.vht_group_notif; every other member of the two unions
 * is left out (union members share their start offset, so the offsets of
 * the members kept are the real ones).
 *
 * SPDX-FileCopyrightText: 2001-2002, SSH Communications Security Corp and Jouni Malinen
 * SPDX-FileCopyrightText: 2002-2003, Jouni Malinen
 * SPDX-FileCopyrightText: 2005, Devicescape Software, Inc.
 * SPDX-FileCopyrightText: 2006, Michael Wu
 * SPDX-FileCopyrightText: 2013 - 2014 Intel Mobile Communications GmbH
 * SPDX-FileCopyrightText: 2016 - 2017 Intel Deutschland GmbH
 * SPDX-FileCopyrightText: 2018 - 2026 Intel Corporation
 * SPDX-FileCopyrightText: 2026 c4ffein (reduction)
 */
#ifndef SHIM_LINUX_IEEE80211_H
#define SHIM_LINUX_IEEE80211_H

/* libc first: tools/include macros must not meet libc declarations later */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include <linux/types.h>
#include <linux/compiler.h>
#include <linux/kernel.h>	/* min_t, cpu_to_le16/32, le16/32_to_cpu */
#include <linux/bitfield.h>	/* le32_get_bits */
#include <linux/if_ether.h>

#define WLAN_MEMBERSHIP_LEN 8
#define WLAN_USER_POSITION_LEN 16

/* include/linux/ieee80211-eht.h */
#define IEEE80211_MLD_MAX_NUM_LINKS	15

struct ieee80211_mgmt {
	__le16 frame_control;
	__le16 duration;
	u8 da[ETH_ALEN];
	u8 sa[ETH_ALEN];
	u8 bssid[ETH_ALEN];
	__le16 seq_ctrl;
	union {
		struct {
			u8 category;
			u8 action_code;
			union {
				struct {
					u8 operating_mode;
				} __packed vht_opmode_notif;
				struct {
					u8 membership[WLAN_MEMBERSHIP_LEN];
					u8 position[WLAN_USER_POSITION_LEN];
				} __packed vht_group_notif;
			};
		} __packed action;
	} u;
} __packed;

/* The real VHT definitions, straight from the kernel checkout
 * (-DKERNEL_IEEE80211_VHT_H='"<kernel>/include/linux/ieee80211-vht.h"'). */
#include KERNEL_IEEE80211_VHT_H

#endif /* SHIM_LINUX_IEEE80211_H */
