/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/afs/addr_list.c  afs_alloc_addrlist(), afs_merge_fs_addr4(),
**            afs_merge_fs_addr6(), afs_get_addrlist(), afs_put_addrlist()
** Property:  model test.  An address list fed any sequence of IPv4 and IPv6
**            merges is, after every merge, the set of distinct addresses
**            seen so far, cut at its capacity, against a plain array: no
**            duplicate, nothing lost while there is room, nothing added
**            once full; nr_ipv4 counts the IPv4 entries, which come first;
**            each run is sorted by peer pointer; every listed peer holds
**            exactly one reference and no other peer holds any (the
**            reference taken for a duplicate, or for an address that found
**            the list full, is given back); a failed peer lookup returns
**            its error and changes nothing.  Capacity is min(nr, 64).  The
**            list survives until its last reference is put, and then
**            releases every peer and its memory
** Contract:  addr_list.c:56-78 (allocation: nr clamped to
**            AFS_MAX_ADDRESSES, usage 1), :280-364 (the two merges:
**            "Merge an IPv4/IPv6 entry into a fileserver address list",
**            full list => 0, duplicate => put the peer and 0, insert in
**            peer order, IPv4 before IPv6), :16-54 (get / put / free).
**            Callers: fs/afs/vlclient.c:203-227 (VL.GetAddrsU, IPv4),
**            :463-510 (YFSVL.GetEndpoints, both families mixed in wire
**            order), fs/afs/vl_list.c:97-130 (DNS), and afs_parse_text_addrs
** Inputs:    capacity asked: 0..6, or a boundary (63, 64, 65, 255: callers
**            pass up to a u8 count); 0..capacity+8 merges of addresses from
**            a pool small enough to repeat (index 0..capacity+5, two
**            ports, both families); peer pointers in a drawn order; an
**            optional lookup failure at a drawn merge; 0..2 extra
**            get/put pairs before the final put
** Would catch: an insert past the end of addrs[] (ASan: the list is
**            allocated at its exact size); a memmove of one entry too few
**            or too many; an IPv6 entry inserted among the IPv4 ones or
**            nr_ipv4 not maintained; a duplicate kept when it sorts into
**            the other half; a peer reference leaked on the duplicate path;
**            a list freed on a put that is not the last, or never freed
** Artifact risk: peers are slots of a static array (common.h); "same
**            address and port => same pointer" is the only rxrpc behaviour
**            the merges depend on. */
#include "hegel_c.h"
#include "common.h"

#define MAX_OPS 80                            /* 64 + 8, and room */

/* Pool address #idx of a family: distinct per idx, nothing special. */
static
void
pool_addr (
struct t_addr *             a,
int                         v6,
int                         idx,
unsigned                    port)
{
  memset (a, 0, sizeof (*a));
  a->v6   = v6;
  a->port = port;
  if (v6) {
    a->a[0]  = 0xfd;
    a->a[14] = (unsigned char) (idx >> 8);
    a->a[15] = (unsigned char) (idx & 0xff);
  }
  else {
    a->a[0] = 10;
    a->a[2] = (unsigned char) (idx >> 8);
    a->a[3] = (unsigned char) (idx & 0xff);
  }
}

static
void
test_merge_model (
hegel_testcase *            tc)
{
  struct t_addr *     model = hegel_alloc (tc, MAX_OPS * sizeof (*model));
  struct afs_addr_list * alist;
  char                when[64];
  int                 nr;                     /* capacity asked for */
  int                 cap;                    /* capacity due */
  int                 nops;
  int                 fail_at;
  int                 extra;
  int                 nmodel = 0;
  int                 i;

  shim_reset ();
  if (hegel_draw_bool (tc)) {
    static const int    edges[] = { 63, 64, 65, 255 };

    nr = edges[hegel_draw_int (tc, 0, 3)];
  }
  else
    nr = hegel_draw_int (tc, 0, 6);
  cap     = (nr < (int) AFS_MAX_ADDRESSES) ? nr : (int) AFS_MAX_ADDRESSES;
  nops    = hegel_draw_int (tc, 0, cap + 8);
  fail_at = hegel_draw_bool (tc) ? hegel_draw_int (tc, 0, nops) : -1;
  extra   = hegel_draw_int (tc, 0, 2);
  t_gen_peer_order (tc, nops);

  alist = afs_alloc_addrlist ((unsigned int) nr);
  HEGEL_ASSERT (alist != NULL, "afs_alloc_addrlist(%d) failed with memory available", nr);
  HEGEL_ASSERT_EQ ((int) alist->max_addrs, cap, "capacity for nr=%d", nr);
  HEGEL_ASSERT_EQ ((int) alist->nr_addrs, 0);
  HEGEL_ASSERT_EQ (refcount_read (&alist->usage), 1u);

  shim_lookup_fail_at  = fail_at;             /* counts lookups, not merges: a full list asks for none */
  shim_lookup_fail_err = -ENOMEM;

  hegel_start_span (tc, HEGEL_SPAN_LIST);
  for (i = 0; i < nops; i ++) {
    struct t_addr       a;
    long                lookups = shim_lookup_calls;
    int                 v6;
    int                 idx;
    unsigned            port;
    int                 will_fail;
    int                 rc;

    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    v6   = hegel_draw_bool (tc);
    idx  = hegel_draw_int (tc, 0, cap + 5);
    port = hegel_draw_bool (tc) ? 7001 : 7000;
    hegel_stop_span (tc, 0);
    pool_addr (&a, v6, idx, port);

    /* A full list returns before the lookup (addr_list.c:290, :334). */
    will_fail = (nmodel < cap && lookups == fail_at);

    if (v6) {
      __be32              x[4];

      memcpy (x, a.a, 16);
      rc = afs_merge_fs_addr6 (&t_net, alist, x, (u16) port);
    }
    else {
      __be32              x;

      memcpy (&x, a.a, 4);
      rc = afs_merge_fs_addr4 (&t_net, alist, x, (u16) port);
    }

    snprintf (when, sizeof (when), "after merge #%d (%s idx %d port %u)", i,
              v6 ? "IPv6" : "IPv4", idx, port);
    if (will_fail)
      HEGEL_ASSERT_EQ (rc, -ENOMEM, "%s: the lookup failed", when);
    else {
      HEGEL_ASSERT_EQ (rc, 0, "%s", when);
      t_model_add (model, &nmodel, cap, &a);
    }
    t_check_alist (alist, model, nmodel, 1, when);
    HEGEL_ASSERT_EQ (shim_peer_refs (), (long) nmodel, "%s: peer references held in total", when);
  }
  hegel_stop_span (tc, 0);

  /* References: `extra` gets, then as many puts, leave the list alive. */
  for (i = 0; i < extra; i ++)
    HEGEL_ASSERT (afs_get_addrlist (alist, afs_alist_trace_get_estate) == alist,
                  "afs_get_addrlist does not return its argument");
  for (i = 0; i < extra; i ++)
    afs_put_addrlist (alist, afs_alist_trace_put_estate);
  shim_rcu_drain ();
  HEGEL_ASSERT_EQ (shim_live, 1L, "the list after %d get/put pairs", extra);
  t_check_alist (alist, model, nmodel, 1, "after the get/put pairs");

  afs_put_addrlist (alist, afs_alist_trace_put_estate);
  t_assert_all_released ("after the last put");

  afs_put_addrlist (NULL, afs_alist_trace_put_estate);  /* documented no-ops (:36, :49) */
  HEGEL_ASSERT (afs_get_addrlist (NULL, afs_alist_trace_get_estate) == NULL,
                "afs_get_addrlist(NULL) is not NULL");
}

int
main (void)
{
  hegel_run_test_n (test_merge_model, 2000);
  return (0);
}
