/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/afs/addr_list.c  afs_merge_fs_addr6()
** Property:  the socket address afs_merge_fs_addr6() hands to
**            rxrpc_kernel_lookup_peer() is fully determined by its
**            arguments: sin6_flowinfo and sin6_scope_id are 0 whatever the
**            stack held before the call (AFS has no flow label and no scope
**            to give; an address list entry is 16 address bytes and a port)
** Contract:  the address is a local `struct sockaddr_rxrpc srx`
**            (addr_list.c:330) of which :337-342 assign srx_family,
**            transport_type, transport_len, sin6_family, sin6_port and
**            sin6_addr.  rxrpc_kernel_lookup_peer() -> rxrpc_create_peer()
**            copies the WHOLE struct into the peer (net/rxrpc/
**            peer_object.c:295), and every packet to that peer is sent
**            with msg_name = &peer->srx.transport (net/rxrpc/output.c:259,
**            :386, :669); udpv6_sendmsg() then reads sin6_scope_id, and
**            uses a non-zero one as the output interface for a link-local
**            destination (net/ipv6/udp.c:1592-1595), and sin6_flowinfo
**            when the socket sends flow labels (:1575).
**            rxrpc_validate_address() (net/rxrpc/af_rxrpc.c:97-123) zeroes
**            the bytes past an IPv4 address but nothing of an IPv6 one.
**            The other AFS user of the lookup zeroes first (fs/afs/
**            rxrpc.c:64, memset(&srx, 0, sizeof(srx)) before binding)
** Inputs:    any 16 address bytes, any port, a non-zero byte the stack is
**            filled with before each of two calls (a deep callee writes it
**            over the region the next call's frame will occupy; the lookup
**            stand-in also overwrites the srx it was given, as its real
**            counterpart may: it takes a non-const pointer and does write
**            for IPv4)
** Would catch: struct members the function never assigns reaching rxrpc
**            with whatever the kernel stack held (uninitialised stack; the
**            pre-peer-pinning code filled a kzalloc'ed list entry instead)
** Artifact risk: (1) a kernel built with CONFIG_INIT_STACK_ALL_ZERO (the
**            default where the compiler supports it) zero-fills the local
**            and hides this; the C source still leaves the members
**            unassigned, and CONFIG_INIT_STACK_NONE / _PATTERN builds
**            expose it.  (2) The test needs the real stack: ASan's fake
**            stack (detect_stack_use_after_return) hands out fresh zeroed
**            frames and would make this test pass for the wrong reason, so
**            __asan_default_options() below turns it off; an ASAN_OPTIONS
**            that turns it back on turns the test into a no-op, never into
**            a false failure: if the function assigned the members, no
**            stack content could make them non-zero.  (3) srx_service is
**            unassigned too (IPv4 and IPv6); the readers of srx_service in
**            net/rxrpc go through a call's dest_srx, which sets it itself
**            (call_object.c:210), so it is printed, not asserted. */
#include "hegel_c.h"
#include "common.h"

/* The real stack, please: see "Artifact risk" (2). */
const char * __asan_default_options (void);

__attribute__ ((__no_sanitize_address__, __used__, __visibility__ ("default")))
const char *
__asan_default_options (void)
{
  return ("detect_stack_use_after_return=0");
}

/* Fill 2 KB of stack below the caller with `fill`: where the frames of the
** next call from the same caller will be.  Not instrumented by ASan, so
** that no redzone sits between the caller's frame and pad[]: the fill
** starts a few words below the caller. */
static
SHIM_NOINLINE
__attribute__ ((__no_sanitize_address__))
void
dirty_stack (
unsigned char               fill)
{
  volatile unsigned char pad[2048];
  size_t                 i;

  for (i = 0; i < sizeof (pad); i ++)
    pad[i] = fill;
}

/* Its own frame, so that an inlined afs_merge_fs_addr6() still has its
** locals below the test function's frame. */
static
SHIM_NOINLINE
int
merge6_in_fresh_frame (
struct afs_addr_list *      alist,
__be32 *                    xdr,
u16                         port)
{
  return (afs_merge_fs_addr6 (&t_net, alist, xdr, port));
}

static
void
test_merge6_srx_init (
hegel_testcase *            tc)
{
  struct afs_addr_list * alist[2];
  __be32              xdr[4];
  unsigned char       addr[16];
  char                note[96];
  int                 fill;
  unsigned            port;
  int                 i;

  shim_reset ();
  for (i = 0; i < 16; i ++)
    addr[i] = (unsigned char) hegel_draw_int (tc, 0, 255);
  port = (unsigned) hegel_draw_int (tc, 0, 65535);
  fill = hegel_draw_int (tc, 1, 255);
  memcpy (xdr, addr, 16);
  snprintf (note, sizeof (note), "stack fill byte 0x%02x, port %u", (unsigned) fill, port);
  hegel_note (tc, note);

  shim_lookup_scribble = fill;                /* the lookup leaves `fill` in the srx it was given */
  for (i = 0; i < 2; i ++) {
    int                 rc;

    alist[i] = afs_alloc_addrlist (1);
    HEGEL_ASSERT (alist[i] != NULL, "afs_alloc_addrlist(1) failed with memory available");
    dirty_stack ((unsigned char) fill);
    rc = merge6_in_fresh_frame (alist[i], xdr, (u16) port);
    HEGEL_ASSERT_EQ (rc, 0, "merge #%d", i);
  }
  shim_lookup_scribble = 0;

  HEGEL_ASSERT_EQ (shim_srx_logged, 2, "one lookup per merge");
  for (i = 0; i < 2; i ++) {
    const struct sockaddr_rxrpc * srx = &shim_srx_log[i];

    /* What the function does assign, first: the test is looking at the
    ** right bytes. */
    HEGEL_ASSERT (srx->srx_family == AF_RXRPC && srx->transport_type == SOCK_DGRAM &&
                  srx->transport_len == sizeof (struct sockaddr_in6) &&
                  srx->transport.sin6.sin6_family == AF_INET6 &&
                  memcmp (&srx->transport.sin6.sin6_addr, addr, 16) == 0,
                  "call #%d: the assigned part of the address is not what was asked for", i);
    HEGEL_ASSERT (srx->transport.sin6.sin6_scope_id == 0 &&
                  srx->transport.sin6.sin6_flowinfo == 0,
                  "call #%d: afs_merge_fs_addr6() gave rxrpc sin6_scope_id=0x%08x "
                  "sin6_flowinfo=0x%08x (srx_service=0x%04x); it assigns none of them, "
                  "the stack held 0x%02x bytes", i,
                  (unsigned) srx->transport.sin6.sin6_scope_id,
                  (unsigned) srx->transport.sin6.sin6_flowinfo,
                  (unsigned) srx->srx_service, (unsigned) fill);
  }

  afs_put_addrlist (alist[0], afs_alist_trace_put_estate);
  afs_put_addrlist (alist[1], afs_alist_trace_put_estate);
  t_assert_all_released ("after putting both lists");
}

int
main (void)
{
  hegel_run_test_n (test_merge6_srx_init, 500);
  return (0);
}
