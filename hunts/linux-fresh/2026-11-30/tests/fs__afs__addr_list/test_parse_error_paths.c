/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/afs/addr_list.c  afs_parse_text_addrs() error exits, with
**            afs_merge_fs_addr4/6() and afs_put_addrlist() behind them
** Property:  when an allocation or a peer lookup fails while a well-formed
**            list is being parsed, the call returns that error (-ENOMEM for
**            an allocation, the lookup's own code for a lookup), and after
**            a grace period nothing it allocated is left and no peer
**            reference is held: every address merged before the failure
**            gives its peer back.  With no failure the same input parses,
**            and putting the result releases everything too
** Contract:  addr_list.c:140-151 (the three allocations: server list, dummy
**            server, address list; "return ERR_PTR(-ENOMEM)" / "goto
**            error_vl" / "goto error"), :219-224 (a merge error ends the
**            parse), :240-244 (the error exits put the address list, whose
**            RCU callback at :16-25 puts each peer, then the server list);
**            afs_merge_fs_addr4/6 at :300-302 and :344-346 pass the
**            lookup's error on.  rxrpc_kernel_lookup_peer() returns "a
**            negative error code if the address is invalid or unsupported"
**            or -ENOMEM (net/rxrpc/af_rxrpc.c:263-287)
** Inputs:    1..6 well-formed elements (as test_parse_roundtrip.c, ','
**            lists); fail_alloc: which allocation returns NULL (0..2) or
**            none; fail_lookup: which lookup fails (0..n-1) or none, with
**            -ENOMEM or -EAFNOSUPPORT.  Both drawn before the call
** Would catch: an error exit that skips afs_put_addrlist() or
**            afs_put_vlserverlist(); peers of already-merged addresses not
**            put; a put of a peer that was never taken (refcount below
**            zero); a stale `ret` returned instead of the failure; success
**            reported after a failure
** Artifact risk: afs_alloc_vlserver_list(), afs_alloc_vlserver() and
**            afs_put_vlserverlist() are stand-ins for fs/afs/vl_list.c
**            (shim/afs_vl_list_standin.h), one allocation each like the
**            originals: a leak found on the "server list" side would need
**            checking against the real vl_list.c.  The address-list side is
**            the file under test. */
#include "hegel_c.h"
#include "common.h"

#define NTOK 6

static
void
test_parse_error_paths (
hegel_testcase *            tc)
{
  struct t_tok        toks[NTOK];
  struct t_addr       model[NTOK];
  char                buf[NTOK * (T_TOK_MAX + 1) + 8];
  struct afs_vlserver_list * vllist;
  char *              text;
  char                note[160];
  int                 ntok;
  int                 fail_alloc;
  int                 fail_lookup;
  int                 fail_err;
  long                expect;                 /* 0: success */
  int                 nmodel = 0;
  int                 n = 0;
  int                 i;

  shim_reset ();
  ntok = hegel_draw_int (tc, 1, NTOK);
  for (i = 0; i < ntok; i ++) {
    if (i > 0)
      buf[n ++] = ',';
    t_gen_tok (tc, &toks[i], -1, 1, AFS_VL_PORT, toks, i, 3);
    n += t_fmt_tok (buf + n, &toks[i]);
    t_model_add (model, &nmodel, ntok, &toks[i].addr);
  }
  fail_alloc  = hegel_draw_int (tc, -1, 2);
  fail_lookup = hegel_draw_int (tc, -1, ntok - 1);
  fail_err    = hegel_draw_bool (tc) ? -ENOMEM : -EAFNOSUPPORT;

  /* The three allocations come before the first lookup, and every element
  ** costs one lookup: the list is as long as the element count, so it is
  ** never full before the last element (addr_list.c:290, :334). */
  if (fail_alloc >= 0)
    expect = -ENOMEM;
  else if (fail_lookup >= 0)
    expect = fail_err;
  else
    expect = 0;

  text = t_text_dup (buf, (size_t) n);
  t_note_text (tc, "text, delim ','", text, (size_t) n);
  snprintf (note, sizeof (note), "allocation %d fails, lookup %d fails with %d (-1: none)",
            fail_alloc, fail_lookup, fail_err);
  hegel_note (tc, note);

  shim_alloc_fail_at   = fail_alloc;
  shim_lookup_fail_at  = fail_lookup;
  shim_lookup_fail_err = fail_err;
  vllist = afs_parse_text_addrs (&t_net, text, (size_t) n, ',', VL_SERVICE, AFS_VL_PORT);
  shim_alloc_fail_at  = -1;
  shim_lookup_fail_at = -1;

  if (expect != 0) {
    HEGEL_ASSERT (IS_ERR (vllist), "the parse succeeded although a step failed");
    HEGEL_ASSERT_EQ (PTR_ERR (vllist), expect, "error returned against error injected");
  }
  else {
    HEGEL_ASSERT (! IS_ERR (vllist), "a well-formed list was rejected: %ld", PTR_ERR (vllist));
    HEGEL_ASSERT (vllist != NULL && vllist->nr_servers == 1 &&
                  vllist->servers[0].server != NULL &&
                  vllist->servers[0].server->addresses != NULL,
                  "success without one server carrying an address list");
    t_check_alist (vllist->servers[0].server->addresses, model, nmodel, 1, "parsed list");
    afs_put_vlserverlist (&t_net, vllist);
  }
  t_assert_all_released (expect != 0 ? "after the failed parse" : "after putting the result");
  free (text);
}

int
main (void)
{
  hegel_run_test_n (test_parse_error_paths, 2000);
  return (0);
}
