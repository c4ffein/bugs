/* SPDX-License-Identifier: GPL-2.0-or-later WITH Linux-syscall-note */
/*
 * Modified for hegel-c, 2026: a minimal excerpt for a userspace test build.
 * Only the layouts fs/afs/addr_list.c fills in are kept, from Linux v7.4-rc2:
 * struct sockaddr_rxrpc (include/uapi/linux/rxrpc.h), struct in_addr and
 * struct sockaddr_in (include/uapi/linux/in.h), struct in6_addr and struct
 * sockaddr_in6 (include/uapi/linux/in6.h), and the AF_ and SOCK_ numbers the
 * file uses (include/linux/socket.h, include/linux/net.h).  The struct tags
 * are renamed by macros so that no libc socket header can clash with them;
 * __kernel_sa_family_t is spelled out as unsigned short.  Not the kernel's
 * headers: do not use outside this test directory.
 *
 * SPDX-FileCopyrightText: 2007 Red Hat, Inc. (struct sockaddr_rxrpc)
 * SPDX-FileCopyrightText: Linux kernel contributors (in.h, in6.h, socket.h)
 * SPDX-FileCopyrightText: 2026 c4ffein (the modifications)
 */
#ifndef AFS_SHIM_LINUX_RXRPC_H
#define AFS_SHIM_LINUX_RXRPC_H

#include "afs_shim_base.h"

#define in_addr        afs_shim_in_addr
#define in6_addr       afs_shim_in6_addr
#define sockaddr_in    afs_shim_sockaddr_in
#define sockaddr_in6   afs_shim_sockaddr_in6
#define sockaddr_rxrpc afs_shim_sockaddr_rxrpc

struct in_addr {
	__be32	s_addr;
};

struct sockaddr_in {
	unsigned short	sin_family;	/* Address family		*/
	__be16		sin_port;	/* Port number			*/
	struct in_addr	sin_addr;	/* Internet address		*/
	unsigned char	__pad[8];	/* Pad to size of `struct sockaddr'. */
};

struct in6_addr {
	union {
		__u8		u6_addr8[16];
		__be16		u6_addr16[8];
		__be32		u6_addr32[4];
	} in6_u;
};

struct sockaddr_in6 {
	unsigned short int	sin6_family;    /* AF_INET6 */
	__be16			sin6_port;      /* Transport layer port # */
	__be32			sin6_flowinfo;  /* IPv6 flow information */
	struct in6_addr		sin6_addr;      /* IPv6 address */
	__u32			sin6_scope_id;  /* scope id (new in RFC2553) */
};

/*
 * RxRPC socket address
 */
struct sockaddr_rxrpc {
	unsigned short		srx_family;	/* address family */
	__u16			srx_service;	/* service desired */
	__u16			transport_type;	/* type of transport socket (SOCK_DGRAM) */
	__u16			transport_len;	/* length of transport address */
	union {
		unsigned short family;		/* transport address family */
		struct sockaddr_in sin;		/* IPv4 transport address */
		struct sockaddr_in6 sin6;	/* IPv6 transport address */
	} transport;
};

#undef AF_INET
#undef AF_INET6
#undef AF_RXRPC
#undef SOCK_DGRAM
#define AF_INET		2	/* Internet IP Protocol 	*/
#define AF_INET6	10	/* IP version 6			*/
#define AF_RXRPC	33	/* RxRPC sockets 		*/
#define SOCK_DGRAM	2

/* The build is little-endian (x86-64): network order is a byte swap. */
static inline __be16 afs_shim_htons(unsigned short host)
{
	return (__be16)__builtin_bswap16(host);
}
#undef htons
#define htons(x) afs_shim_htons(x)

#endif /* AFS_SHIM_LINUX_RXRPC_H */
