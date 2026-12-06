/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    fs/afs/addr_list.c  afs_dns_query()
** Property:  for every answer of the DNS upcall: (1) a failed query is
**            returned as its error and allocates nothing; (2) a payload of
**            more than one byte that starts with a zero byte goes to the
**            binary parser, whole, and that parser's result is returned;
**            every other payload is parsed as ','-separated text with the
**            VL port as default, giving the addresses written or the
**            parser's error (-EDESTADDRREQ for an empty payload, -EINVAL
**            for text that is no address list); (3) the expiry is the
**            key's, or now + 60 s when the key has none; (4) the payload
**            copy is freed exactly once on every path: after the returned
**            list is put, nothing is allocated
** Contract:  addr_list.c:247-278 ("Perform a DNS query for VL servers and
**            build a up an address list"); dns_query() returns the payload
**            length and a kmemdup_nul() copy the caller must free
**            (net/dns_resolver/dns_query.c:45-56, :119-129).  Caller:
**            fs/afs/cell.c:485, which stores the expiry and the list
** Inputs:    one of: query error (-ENOKEY, -ENODATA, -ENOMEM...); binary
**            payload (0x00 then 1..31 arbitrary bytes); empty payload; a
**            single byte (0x00 or a letter); a well-formed text list of
**            1..4 addresses; a well-formed list with a letter appended.
**            Key expiry 0 or a time; the caller's expiry variable starts
**            with a drawn value
** Would catch: the payload leaked on a parse error or freed twice (ASan);
**            the one-byte payload "\0" read as binary, or a binary payload
**            read as text; the default expiry applied over a real one, or
**            not applied; the wrong default port or delimiter for the text
**            form
** Artifact risk: dns_query() and afs_extract_vlserver_list() are scripted
**            stand-ins (common.h); the binary parser itself is fs/afs/
**            vl_list.c's business.  No empty elements in the text lists
**            (test_parse_terminates.c). */
#include "hegel_c.h"
#include "common.h"

#define NTOK 4

static
void
test_dns_query (
hegel_testcase *            tc)
{
  static char         cell_name[] = "example.org";
  struct afs_cell     cell;
  struct t_tok        toks[NTOK];
  struct t_addr       model[NTOK];
  char                payload[NTOK * (T_TOK_MAX + 1) + 40];
  char                note[96];
  struct afs_vlserver_list * vllist;
  time64_t            expiry;
  time64_t            expiry_before;
  time64_t            key_expiry;
  int                 kind;
  long                expect = 0;             /* expected error, 0: a list */
  int                 binary = 0;
  int                 query_err = 0;
  int                 nmodel = 0;
  int                 n = 0;
  int                 i;

  shim_reset ();
  memset (&cell, 0, sizeof (cell));
  cell.net      = &t_net;
  cell.name     = cell_name;
  cell.name_len = (u8) strlen (cell_name);

  kind = hegel_draw_int (tc, 0, 5);
  switch (kind) {
    case 0 : {                                /* the upcall failed */
      static const int    errs[] = { -ENOKEY, -ENODATA, -ENOMEM, -EKEYEXPIRED, -ETIMEDOUT };

      query_err = errs[hegel_draw_int (tc, 0, 4)];
      expect    = query_err;
      break;
    }
    case 1 :                                  /* binary: 0x00, then at least one byte */
      n = 1 + hegel_draw_bytes (tc, 1, 31, (uint8_t *) payload + 1, 31);
      payload[0] = 0;
      binary     = 1;
      break;
    case 2 :                                  /* empty */
      expect = -EDESTADDRREQ;
      break;
    case 3 :                                  /* one byte: never binary (addr_list.c:268) */
      payload[n ++] = hegel_draw_bool (tc) ? '\0' : 'x';
      expect = -EINVAL;
      break;
    default :                                 /* text; kind 5: with a letter after it */
      n = 0;
      {
        int                 ntok = hegel_draw_int (tc, 1, NTOK);

        for (i = 0; i < ntok; i ++) {
          if (i > 0)
            payload[n ++] = ',';
          t_gen_tok (tc, &toks[i], -1, 1, AFS_VL_PORT, toks, i, 3);
          n += t_fmt_tok (payload + n, &toks[i]);
          t_model_add (model, &nmodel, ntok, &toks[i].addr);
        }
      }
      if (kind == 5) {
        payload[n ++] = 'z';
        expect = -EINVAL;
      }
      break;
  }
  key_expiry    = hegel_draw_bool (tc) ? 0 : (time64_t) hegel_draw_i64 (tc, 1, 4000000000LL);
  expiry_before = (time64_t) hegel_draw_i64 (tc, 0, 4000000000LL);
  expiry        = expiry_before;
  payload[n]    = '\0';

  t_note_text (tc, "payload", payload, (size_t) n);
  snprintf (note, sizeof (note), "kind %d, query error %d, key expiry %lld", kind, query_err,
            (long long) key_expiry);
  hegel_note (tc, note);

  shim_dns_err     = query_err;
  shim_dns_payload = payload;
  shim_dns_len     = (size_t) n;
  shim_dns_expiry  = key_expiry;

  vllist = afs_dns_query (&cell, &expiry);

  HEGEL_ASSERT_EQ (shim_dns_calls, 1L, "one upcall per query");
  HEGEL_ASSERT_EQ (shim_extract_calls, (long) binary, "calls to the binary parser");
  if (binary) {
    HEGEL_ASSERT_EQ (shim_extract_len, (size_t) n, "bytes given to the binary parser");
    HEGEL_ASSERT_EQ (shim_extract_first, 0, "first byte given to the binary parser");
  }

  if (expect != 0) {
    HEGEL_ASSERT (IS_ERR (vllist), "a list was returned where error %ld was due", expect);
    HEGEL_ASSERT_EQ (PTR_ERR (vllist), expect);
  }
  else {
    HEGEL_ASSERT (! IS_ERR (vllist) && vllist != NULL, "error %ld where a list was due",
                  PTR_ERR (vllist));
    if (! binary) {
      HEGEL_ASSERT (vllist->nr_servers == 1 && vllist->servers[0].server != NULL &&
                    vllist->servers[0].server->addresses != NULL,
                    "text payload: no server carrying an address list");
      t_check_alist (vllist->servers[0].server->addresses, model, nmodel, 1, "list from DNS text");
    }
    afs_put_vlserverlist (&t_net, vllist);
  }
  if (query_err == 0)
    HEGEL_ASSERT_EQ ((long long) expiry,
                     (long long) (key_expiry != 0 ? key_expiry : shim_now + 60),
                     "expiry handed back (key expiry %lld)", (long long) key_expiry);
  t_assert_all_released ("after the query");
}

int
main (void)
{
  hegel_run_test_n (test_dns_query, 1500);
  return (0);
}
