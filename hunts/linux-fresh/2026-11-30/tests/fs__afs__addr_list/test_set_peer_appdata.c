/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/afs/addr_list.c  afs_set_peer_appdata()
** Property:  after afs_set_peer_appdata(server, old, new), every peer in
**            the NEW address list carries the server as its app data, and
**            every peer that was only in the OLD list carries none, for
**            lists built the only way the kernel builds them, by
**            afs_merge_fs_addr4() and afs_merge_fs_addr6()
** Contract:  addr_list.c:366 ("Set the app data on the rxrpc peers an
**            address list points to"), :376-387 (no old list: set all; no
**            new list: clear all), :389-392 ("Walk through the two lists
**            simultaneously, setting new peers and clearing old ones.  The
**            two lists are ordered by pointer to peer record").  Callers:
**            fs/afs/fs_probe.c:267 (a server's endpoint list replaced:
**            old = the list in use, new = the one just fetched) and
**            fs/afs/server.c:488 (server destroyed: new = NULL).  What
**            relies on it: fs/afs/server.c:24 afs_find_server(), which maps
**            the peer of an incoming call back to its server through this
**            app data (fs/afs/rxrpc.c:795)
** Inputs:    a pool of 1..8 addresses, IPv4 and IPv6, each in the old
**            list, the new list, both or neither; either list may be
**            absent (never both: fs_probe.c:266 only calls when they
**            differ); peer pointers in a drawn order.  The old list is
**            first installed with afs_set_peer_appdata(server, NULL, old),
**            as a new server's list is, and that is checked
** Would catch: a walk that assumes an order the lists do not have: the
**            merges sort the IPv4 entries and the IPv6 entries as two
**            separate runs (addr_list.c:304, :348), so a list holding both
**            families is not sorted as a whole, and a peer present in both
**            lists can be passed over, set, and then cleared with the rest
**            of the old list; a tail loop that clears the wrong list; an
**            address common to both lists cleared
** Artifact risk: peer pointers come from a static array in a drawn order
**            (common.h).  In the kernel they are slab addresses: an IPv6
**            peer below an IPv4 peer is as likely as the reverse.  The
**            property is stated on the peers, not on the order of calls. */
#include "hegel_c.h"
#include "common.h"

#define NPOOL 8

static char         server_object[16];        /* something for the app data to point at */

static
struct afs_addr_list *
build_list (
const struct t_addr *       pool,
const int *                 member,
int                         npool)
{
  struct afs_addr_list * alist = afs_alloc_addrlist ((unsigned int) npool);
  int                    i;

  HEGEL_ASSERT (alist != NULL, "afs_alloc_addrlist(%d) failed with memory available", npool);
  for (i = 0; i < npool; i ++) {
    int                 rc;

    if (! member[i])
      continue;
    if (pool[i].v6) {
      __be32              x[4];

      memcpy (x, pool[i].a, 16);
      rc = afs_merge_fs_addr6 (&t_net, alist, x, (u16) pool[i].port);
    }
    else {
      __be32              x;

      memcpy (&x, pool[i].a, 4);
      rc = afs_merge_fs_addr4 (&t_net, alist, x, (u16) pool[i].port);
    }
    HEGEL_ASSERT_EQ (rc, 0, "merging pool address #%d", i);
  }
  return (alist);
}

static
struct rxrpc_peer *
peer_of (
const struct t_addr *       a)
{
  int                 i;

  for (i = 0; i < SHIM_NPEERS; i ++)
    if (t_peer_is (&shim_peers[i], a))
      return (&shim_peers[i]);
  return (NULL);
}

/* "old: v4#2@5 v6#0@1" - family, pool index, peer slot (= pointer rank). */
static
void
note_list (
hegel_testcase *            tc,
const char *                name,
const struct afs_addr_list * alist,
const struct t_addr *       pool,
int                         npool)
{
  char                line[256];
  int                 n;
  int                 i;
  int                 j;

  if (alist == NULL) {
    snprintf (line, sizeof (line), "%s: (none)", name);
    hegel_note (tc, line);
    return;
  }
  n = snprintf (line, sizeof (line), "%s (list order):", name);
  for (i = 0; i < alist->nr_addrs; i ++)
    for (j = 0; j < npool; j ++)
      if (t_peer_is (alist->addrs[i].peer, &pool[j]))
        n += snprintf (line + n, sizeof (line) - (size_t) n, " %s#%d@%d",
                       pool[j].v6 ? "v6" : "v4", j, (int) (alist->addrs[i].peer - shim_peers));
  hegel_note (tc, line);
}

static
void
test_set_peer_appdata (
hegel_testcase *            tc)
{
  struct afs_server * server = (struct afs_server *) server_object;
  unsigned long       data   = (unsigned long) server;
  struct t_addr       pool[NPOOL];
  int                 in_old[NPOOL];
  int                 in_new[NPOOL];
  struct afs_addr_list * old_alist = NULL;
  struct afs_addr_list * new_alist = NULL;
  int                 npool;
  int                 has_old;
  int                 has_new;
  int                 i;

  shim_reset ();
  npool = hegel_draw_int (tc, 1, NPOOL);
  hegel_start_span (tc, HEGEL_SPAN_LIST);
  for (i = 0; i < npool; i ++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    memset (&pool[i], 0, sizeof (pool[i]));
    pool[i].v6   = hegel_draw_bool (tc);
    pool[i].port = 7000;
    pool[i].a[0] = pool[i].v6 ? 0xfd : 10;    /* fd00::i or 10.0.0.i */
    pool[i].a[pool[i].v6 ? 15 : 3] = (unsigned char) (i + 1);
    in_old[i] = hegel_draw_bool (tc);
    in_new[i] = hegel_draw_bool (tc);
    hegel_stop_span (tc, 0);
  }
  hegel_stop_span (tc, 0);
  has_old = hegel_draw_bool (tc);
  has_new = has_old ? hegel_draw_bool (tc) : 1;
  t_gen_peer_order (tc, npool);

  if (has_old)
    old_alist = build_list (pool, in_old, npool);
  if (has_new)
    new_alist = build_list (pool, in_new, npool);
  note_list (tc, "old", old_alist, pool, npool);
  note_list (tc, "new", new_alist, pool, npool);

  /* The state the update starts from: the old list is the server's. */
  if (has_old) {
    afs_set_peer_appdata (server, NULL, old_alist);
    for (i = 0; i < old_alist->nr_addrs; i ++)
      HEGEL_ASSERT (old_alist->addrs[i].peer->app_data == data,
                    "new server: addrs[%d] of its first list did not get the app data", i);
  }

  afs_set_peer_appdata (server, old_alist, new_alist);

  for (i = 0; i < npool; i ++) {
    const struct rxrpc_peer * peer    = peer_of (&pool[i]);
    int                       was_old = has_old && in_old[i];
    int                       is_new  = has_new && in_new[i];

    if (peer == NULL)                         /* in neither list: never looked up */
      continue;
    if (is_new)
      HEGEL_ASSERT (peer->app_data == data,
                    "pool address #%d (%s, peer slot %d) is in the new list%s but its peer's "
                    "app data is 0x%lx, not the server", i, pool[i].v6 ? "IPv6" : "IPv4",
                    (int) (peer - shim_peers), was_old ? " and was in the old one" : "",
                    peer->app_data);
    else if (was_old)
      HEGEL_ASSERT (peer->app_data == 0,
                    "pool address #%d (%s, peer slot %d) left the list but its peer still "
                    "carries app data 0x%lx", i, pool[i].v6 ? "IPv6" : "IPv4",
                    (int) (peer - shim_peers), peer->app_data);
  }

  afs_put_addrlist (old_alist, afs_alist_trace_put_estate);
  afs_put_addrlist (new_alist, afs_alist_trace_put_estate);
  t_assert_all_released ("after putting both lists");
}

int
main (void)
{
  hegel_run_test_n (test_set_peer_appdata, 3000);
  return (0);
}
