/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/afs/addr_list.c  afs_parse_text_addrs(), with
**            afs_merge_fs_addr4(), afs_merge_fs_addr6(), afs_alloc_addrlist()
**            and afs_put_addrlist() behind it
** Property:  format -> parse round trip.  A well-formed list of addresses,
**            written in the forms the parser documents, comes back as ONE
**            dummy VL server whose address list holds exactly the distinct
**            (address, port) pairs written, in the first-come order of
**            capacity: at most AFS_MAX_ADDRESSES (64) of them; an element
**            without "+port" gets the default port; the list keeps its
**            invariants (IPv4 run then IPv6 run, each sorted by peer, one
**            reference per peer); putting the server list releases all of it
** Contract:  addr_list.c:80 ("Parse a text string consisting of delimited
**            addresses"), the forms at :166-217 (ADDR | [ADDR], optional
**            "+port" 0..65535, one delimiter between elements), :103 (given
**            ':', the delimiter is ',' when the text has a ',' or no '.'),
**            :66 and :290/:334 (capacity is min(count, AFS_MAX_ADDRESSES);
**            a full list drops the rest), :304-311 (duplicates folded).
**            Callers: fs/afs/cell.c:181 (delimiter ':', port AFS_VL_PORT),
**            addr_list.c:271 (delimiter ',').  Address syntax is in4_pton()
**            / in6_pton(), net/core/utils.c:119 and :185 (the kernel's own,
**            compiled in)
** Inputs:    1..8 elements, or 66..90 to go past AFS_MAX_ADDRESSES; each
**            IPv4 or IPv6 (zero groups frequent; spelled with or without
**            "::", upper or lower case, optional dotted-quad tail), in
**            brackets or not, with or without "+port"; about one element in
**            four repeats an earlier address in another spelling; separator
**            ',' or ':' (with ':' IPv6 is always bracketed and the first
**            element is IPv4, so the text has a '.'); an optional trailing
**            delimiter; default port AFS_VL_PORT or anything in 0..65535;
**            the peer pointers in a drawn order.  No empty elements (see
**            test_parse_terminates.c)
** Would catch: an address or port mis-decoded (byte order, the default port
**            not applied, a "+port" applied to the wrong element); a
**            duplicate kept or a distinct address dropped; the counting
**            pass and the extraction pass disagreeing (too small a list);
**            a memmove off by one when inserting in peer order; an IPv6
**            address filed in the IPv4 run; a list past 64 entries (ASan:
**            the list is allocated at its exact size)
** Artifact risk: the expected set is the generator's own structured value,
**            not a second parser.  The fake rxrpc peer table (common.h)
**            stands in for rxrpc_kernel_lookup_peer(): same address and
**            port => same pointer, as net/rxrpc/peer_object.c:80 compares. */
#include "hegel_c.h"
#include "common.h"

#define MAX_TOK 90

static
void
test_parse_roundtrip (
hegel_testcase *            tc)
{
  struct t_tok *      toks  = hegel_alloc (tc, MAX_TOK * sizeof (*toks));
  struct t_addr *     model = hegel_alloc (tc, MAX_TOK * sizeof (*model));
  char *              buf   = hegel_alloc (tc, MAX_TOK * (T_TOK_MAX + 1) + 8);
  struct afs_vlserver_list * vllist;
  struct afs_addr_list *     alist;
  char *              text;
  int                 colon;
  int                 many;
  int                 ntok;
  int                 cap;
  unsigned            port;
  char                delim;
  int                 nmodel = 0;
  int                 n = 0;
  int                 i;

  shim_reset ();
  colon = hegel_draw_bool (tc);               /* the separator written in the text */
  many  = (hegel_draw_int (tc, 0, 7) == 7);   /* go past AFS_MAX_ADDRESSES on purpose */
  ntok  = many ? hegel_draw_int (tc, 66, MAX_TOK) : hegel_draw_int (tc, 1, 8);
  port  = hegel_draw_bool (tc) ? (unsigned) hegel_draw_int (tc, 0, 65535) : AFS_VL_PORT;
  cap   = (ntok < (int) AFS_MAX_ADDRESSES) ? ntok : (int) AFS_MAX_ADDRESSES;
  t_gen_peer_order (tc, ntok);

  hegel_start_span (tc, HEGEL_SPAN_LIST);
  for (i = 0; i < ntok; i ++) {
    if (i > 0)
      buf[n ++] = colon ? ':' : ',';
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    t_gen_tok (tc, &toks[i], (colon && i == 0) ? 0 : -1, ! colon, port, toks, i, many ? 8 : 4);
    hegel_stop_span (tc, 0);
    n += t_fmt_tok (buf + n, &toks[i]);
    t_model_add (model, &nmodel, cap, &toks[i].addr);
  }
  hegel_stop_span (tc, 0);
  if (hegel_draw_bool (tc))                   /* a delimiter after the last element */
    buf[n ++] = colon ? ':' : ',';

  /* Given ':', the function reads a text that has a ',' as ','-separated
  ** (addr_list.c:103): both delimiters must then give the same list. */
  delim = colon ? ':' : ',';
  if (! colon && memchr (buf, ',', (size_t) n) != NULL && hegel_draw_bool (tc))
    delim = ':';

  text = t_text_dup (buf, (size_t) n);
  t_note_text (tc, delim == ':' ? "text, delim ':'" : "text, delim ','", text, (size_t) n);

  vllist = afs_parse_text_addrs (&t_net, text, (size_t) n, delim, VL_SERVICE,
                                 (unsigned short) port);

  HEGEL_ASSERT (! IS_ERR (vllist), "a well-formed list of %d addresses was rejected: %ld",
                ntok, PTR_ERR (vllist));
  HEGEL_ASSERT (vllist != NULL && vllist->nr_servers == 1 &&
                vllist->servers[0].server != NULL &&
                vllist->servers[0].server->addresses != NULL,
                "success without one server carrying an address list");
  alist = vllist->servers[0].server->addresses;
  HEGEL_ASSERT_EQ ((int) alist->max_addrs, cap, "capacity for %d elements", ntok);
  t_check_alist (alist, model, nmodel, 1, "parsed list");
  HEGEL_ASSERT_EQ (shim_peer_refs (), (long) alist->nr_addrs,
                   "peer references held against addresses listed");

  afs_put_vlserverlist (&t_net, vllist);
  t_assert_all_released ("after putting the server list");
  free (text);
}

int
main (void)
{
  hegel_run_test_n (test_parse_roundtrip, 2000);
  return (0);
}
