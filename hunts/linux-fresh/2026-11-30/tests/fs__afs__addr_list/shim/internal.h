/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Modified for hegel-c, 2026: a minimal excerpt for a userspace test build
 * of fs/afs/addr_list.c, which includes this file as "internal.h" (through
 * the ksrc/ symlink, see the Makefile).  From Linux v7.4-rc2:
 *
 *   fs/afs/internal.h            struct afs_address, struct afs_addr_list
 *                                (whole); struct afs_vlserver, struct
 *                                afs_vlserver_entry, struct afs_vlserver_list,
 *                                struct afs_net, struct afs_cell (TRIMMED to
 *                                the members addr_list.c and the vl_list.c
 *                                stand-ins touch: no locks, wait queues,
 *                                probe state); the addr_list.c and vl_list.c
 *                                prototypes
 *   include/trace/events/afs.h   enum afs_alist_trace (written out; the
 *                                kernel builds it from a macro list)
 *   fs/afs/afs_vl.h              AFS_VL_PORT, VL_SERVICE
 *
 * Not the kernel's header: do not use outside this test directory.
 *
 * SPDX-FileCopyrightText: 2002, 2007, 2016 Red Hat, Inc.
 * SPDX-FileCopyrightText: 2026 c4ffein (the modifications)
 */
#ifndef AFS_SHIM_INTERNAL_H
#define AFS_SHIM_INTERNAL_H

#include "afs_shim_base.h"
#include <linux/rxrpc.h>
#include <linux/dns_resolver.h>

struct net;
struct socket;
struct rxrpc_peer;
struct afs_server;

#define AFS_VL_PORT		7003	/* volume location service port */
#define VL_SERVICE		52	/* RxRPC service ID for the Volume Location service */

enum afs_alist_trace {
	afs_alist_trace_alloc,
	afs_alist_trace_get_estate,
	afs_alist_trace_get_vlgetcaps,
	afs_alist_trace_get_vlprobe,
	afs_alist_trace_get_vlrotate_set,
	afs_alist_trace_put_estate,
	afs_alist_trace_put_getaddru,
	afs_alist_trace_put_parse_empty,
	afs_alist_trace_put_parse_error,
	afs_alist_trace_put_server_create,
	afs_alist_trace_put_server_oom,
	afs_alist_trace_put_server_update,
	afs_alist_trace_put_vlgetcaps,
	afs_alist_trace_put_vlprobe,
	afs_alist_trace_put_vlrotate_end,
	afs_alist_trace_put_vlrotate_fail,
	afs_alist_trace_put_vlrotate_next,
	afs_alist_trace_put_vlrotate_restart,
	afs_alist_trace_put_vlserver,
	afs_alist_trace_put_vlserver_old,
	afs_alist_trace_free,
};

/* The tracepoint: nothing to record in userspace. */
static inline void trace_afs_alist(unsigned int alist_debug_id, int ref,
				   enum afs_alist_trace reason)
{
}

struct afs_address {
	struct rxrpc_peer	*peer;
	short			last_error;	/* Last error from this address */
	u16			prio;		/* Address priority */
};

/*
 * List of server addresses.
 */
struct afs_addr_list {
	struct rcu_head		rcu;
	refcount_t		usage;
	u32			version;	/* Version */
	unsigned int		debug_id;
	unsigned int		addr_pref_version; /* Version of address preference list */
	unsigned char		max_addrs;
	unsigned char		nr_addrs;
	unsigned char		preferred;	/* Preferred address */
	unsigned char		nr_ipv4;	/* Number of IPv4 addresses */
	enum dns_record_source	source:8;
	enum dns_lookup_status	status:8;
	unsigned long		probe_failed;	/* Mask of addrs that failed locally/ICMP */
	unsigned long		responded;	/* Mask of addrs that responded */
	struct afs_address	addrs[] __counted_by(max_addrs);
#define AFS_MAX_ADDRESSES ((unsigned int)(sizeof(unsigned long) * 8))
};

/* TRIMMED: see the notice at the top. */
struct afs_net {
	struct net		*net;		/* Backpointer to the owning net namespace */
	struct socket		*socket;
};

/* TRIMMED: see the notice at the top. */
struct afs_cell {
	struct afs_net		*net;
	u8			name_len;	/* Length of name */
	char			*name;		/* Cell name, case-flattened and NUL-padded */
};

/* TRIMMED: see the notice at the top. */
struct afs_vlserver {
	struct rcu_head		rcu;
	struct afs_addr_list	__rcu *addresses; /* List of addresses for this VL server */
	unsigned long		flags;
	refcount_t		ref;
	unsigned int		rtt;		/* Server's current RTT in uS */
	unsigned int		debug_id;
	u16			service_id;	/* Service ID we're using */
	u16			port;
	u16			name_len;	/* Length of name */
	char			name[];		/* Server name, case-flattened */
};

struct afs_vlserver_entry {
	u16			priority;	/* Preference (as SRV) */
	u16			weight;		/* Weight (as SRV) */
	enum dns_record_source	source:8;
	enum dns_lookup_status	status:8;
	struct afs_vlserver	*server;
};

/* TRIMMED: see the notice at the top. */
struct afs_vlserver_list {
	struct rcu_head		rcu;
	refcount_t		ref;
	u8			nr_servers;
	u8			index;		/* Server currently in use */
	u8			preferred;	/* Preferred server */
	enum dns_record_source	source:8;
	enum dns_lookup_status	status:8;
	struct afs_vlserver_entry servers[];
};

/*
 * addr_list.c
 */
struct afs_addr_list *afs_get_addrlist(struct afs_addr_list *alist, enum afs_alist_trace reason);
extern struct afs_addr_list *afs_alloc_addrlist(unsigned int nr);
extern void afs_put_addrlist(struct afs_addr_list *alist, enum afs_alist_trace reason);
extern struct afs_vlserver_list *afs_parse_text_addrs(struct afs_net *,
						      const char *, size_t, char,
						      unsigned short, unsigned short);
extern struct afs_vlserver_list *afs_dns_query(struct afs_cell *, time64_t *);

extern int afs_merge_fs_addr4(struct afs_net *net, struct afs_addr_list *addr,
			      __be32 xdr, u16 port);
extern int afs_merge_fs_addr6(struct afs_net *net, struct afs_addr_list *addr,
			      __be32 *xdr, u16 port);
void afs_set_peer_appdata(struct afs_server *server,
			  struct afs_addr_list *old_alist,
			  struct afs_addr_list *new_alist);

/*
 * vl_list.c
 */
extern struct afs_vlserver *afs_alloc_vlserver(const char *, size_t, unsigned short);
extern void afs_put_vlserver(struct afs_net *, struct afs_vlserver *);
extern struct afs_vlserver_list *afs_alloc_vlserver_list(unsigned int);
extern void afs_put_vlserverlist(struct afs_net *, struct afs_vlserver_list *);
extern struct afs_vlserver_list *afs_extract_vlserver_list(struct afs_cell *,
							   const void *, size_t);

#endif /* AFS_SHIM_INTERNAL_H */
