/* SPDX-License-Identifier: GPL-2.0+ WITH Linux-syscall-note */
/*
 * Modified for hegel-c (2026-11-30): userspace stand-in for
 * include/uapi/linux/if_ether.h, reduced to the one constant
 * include/linux/ieee80211-vht.h and the mac80211 shims need.
 * SPDX-FileCopyrightText: Fred N. van Kempen, Donald Becker, Alan Cox, Steve Whitehouse
 * SPDX-FileCopyrightText: 2026 c4ffein (reduction)
 */
#ifndef SHIM_LINUX_IF_ETHER_H
#define SHIM_LINUX_IF_ETHER_H

#ifndef ETH_ALEN
#define ETH_ALEN	6		/* Octets in one ethernet addr	 */
#endif

#endif /* SHIM_LINUX_IF_ETHER_H */
