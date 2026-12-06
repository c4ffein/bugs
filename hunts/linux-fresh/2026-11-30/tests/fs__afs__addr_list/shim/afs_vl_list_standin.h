/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Modified for hegel-c, 2026: stand-ins, for a userspace test build of
 * fs/afs/addr_list.c, for the four fs/afs/vl_list.c functions that file
 * calls (afs_alloc_vlserver, afs_put_vlserver, afs_alloc_vlserver_list,
 * afs_put_vlserverlist; Linux v7.4-rc2, vl_list.c:12-75).  They follow the
 * originals closely enough to be a derived work, hence the kernel's licence:
 * one allocation each, a refcount of one, the server's address list put from
 * an RCU callback.  Differences: no locks or wait queues (trimmed structs,
 * see shim/internal.h), and kfree_rcu() is a call_rcu() of a callback that
 * frees.  vl_list.c is NOT under test here: it cannot be compiled without
 * the DNS payload parser and the cell locking it also contains.
 *
 * SPDX-FileCopyrightText: 2018 Red Hat, Inc.
 * SPDX-FileCopyrightText: 2026 c4ffein (the modifications)
 */
#ifndef AFS_SHIM_VL_LIST_STANDIN_H
#define AFS_SHIM_VL_LIST_STANDIN_H

#include "internal.h"

struct afs_vlserver *afs_alloc_vlserver(const char *name, size_t name_len,
					unsigned short port)
{
	struct afs_vlserver *vlserver;
	static atomic_t debug_ids;

	vlserver = kzalloc_flex(*vlserver, name, name_len + 1);
	if (vlserver) {
		refcount_set(&vlserver->ref, 1);
		vlserver->debug_id = atomic_inc_return(&debug_ids);
		vlserver->rtt = UINT_MAX;
		vlserver->name_len = name_len;
		vlserver->service_id = VL_SERVICE;
		vlserver->port = port;
		memcpy(vlserver->name, name, name_len);
	}
	return vlserver;
}

static void afs_shim_vlserver_rcu(struct rcu_head *rcu)
{
	struct afs_vlserver *vlserver = container_of(rcu, struct afs_vlserver, rcu);

	afs_put_addrlist(rcu_access_pointer(vlserver->addresses),
			 afs_alist_trace_put_vlserver);
	kfree(vlserver);
}

void afs_put_vlserver(struct afs_net *net, struct afs_vlserver *vlserver)
{
	if (vlserver &&
	    refcount_dec_and_test(&vlserver->ref))
		call_rcu(&vlserver->rcu, afs_shim_vlserver_rcu);
}

struct afs_vlserver_list *afs_alloc_vlserver_list(unsigned int nr_servers)
{
	struct afs_vlserver_list *vllist;

	vllist = kzalloc_flex(*vllist, servers, nr_servers);
	if (vllist)
		refcount_set(&vllist->ref, 1);

	return vllist;
}

static void afs_shim_vllist_rcu(struct rcu_head *rcu)
{
	kfree(container_of(rcu, struct afs_vlserver_list, rcu));
}

void afs_put_vlserverlist(struct afs_net *net, struct afs_vlserver_list *vllist)
{
	if (vllist) {
		if (refcount_dec_and_test(&vllist->ref)) {
			int i;

			for (i = 0; i < vllist->nr_servers; i++)
				afs_put_vlserver(net, vllist->servers[i].server);
			call_rcu(&vllist->rcu, afs_shim_vllist_rcu);
		}
	}
}

#endif /* AFS_SHIM_VL_LIST_STANDIN_H */
