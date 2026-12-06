/* SPDX-License-Identifier: GPL-2.0-or-later WITH Linux-syscall-note */
/*
 * Modified for hegel-c, 2026: a minimal excerpt of
 * include/uapi/linux/dns_resolver.h (Linux v7.4-rc2) for a userspace test
 * build.  Kept: the two enums that struct afs_addr_list and struct
 * afs_vlserver_list store in bit-fields.  dns_query() itself is a scripted
 * stand-in defined by the test's common.h.  Not the kernel's header.
 *
 * SPDX-FileCopyrightText: 2018 Red Hat, Inc.
 * SPDX-FileCopyrightText: 2026 c4ffein (the modifications)
 */
#ifndef AFS_SHIM_LINUX_DNS_RESOLVER_H
#define AFS_SHIM_LINUX_DNS_RESOLVER_H

#include "afs_shim_base.h"

/*
 * Source of record included in DNS resolver payload.
 */
enum dns_record_source {
	DNS_RECORD_UNAVAILABLE		= 0, /* No source available (empty record) */
	DNS_RECORD_FROM_CONFIG		= 1, /* From local configuration data */
	DNS_RECORD_FROM_DNS_A		= 2, /* From DNS A or AAAA record */
	DNS_RECORD_FROM_DNS_AFSDB	= 3, /* From DNS AFSDB record */
	DNS_RECORD_FROM_DNS_SRV		= 4, /* From DNS SRV record */
	DNS_RECORD_FROM_NSS		= 5, /* From NSS */
	NR__dns_record_source
};

/*
 * Status of record included in DNS resolver payload.
 */
enum dns_lookup_status {
	DNS_LOOKUP_NOT_DONE		= 0, /* No lookup has been made */
	DNS_LOOKUP_GOOD			= 1, /* Good records obtained */
	DNS_LOOKUP_GOOD_WITH_BAD	= 2, /* Good records, some decoding errors */
	DNS_LOOKUP_BAD			= 3, /* Couldn't decode results */
	DNS_LOOKUP_GOT_NOT_FOUND	= 4, /* Got a "Not Found" result */
	DNS_LOOKUP_GOT_LOCAL_FAILURE	= 5, /* Local failure during lookup */
	DNS_LOOKUP_GOT_TEMP_FAILURE	= 6, /* Temporary failure during lookup */
	DNS_LOOKUP_GOT_NS_FAILURE	= 7, /* Name server failure */
	NR__dns_lookup_status
};

#endif /* AFS_SHIM_LINUX_DNS_RESOLVER_H */
