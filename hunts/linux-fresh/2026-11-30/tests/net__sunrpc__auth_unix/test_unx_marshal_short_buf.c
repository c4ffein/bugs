/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/sunrpc/auth_unix.c  unx_marshal() (through unix_credops.crmarshal)
** Property:  whatever room the stream has left after the fixed call header,
**            unx_marshal either returns 0 having written the whole credential
**            and verifier, or returns -EMSGSIZE; it returns 0 exactly when the
**            encoding fits; and in both cases it stores nothing past the end
**            of the xdr_buf (xdr->end).
** Contract:  net/sunrpc/xdr.c:1269 kernel-doc of xdr_reserve_space ("Checks
**            that we have enough buffer space to encode 'nbytes' more bytes of
**            data"): an encoder writes only where a reservation succeeded;
**            unx_marshal's own marshal_failed path returns -EMSGSIZE for a
**            stream that is too short; net/sunrpc/auth.c:716 (rpcauth_marshcred:
**            on failure "@xdr is in an undefined state", the memory after the
**            buffer is not part of @xdr)
** Inputs:    as test_unx_marshal_wire.c, with 0..24 groups, and a buffer of
**            RPC_CALLHDRSIZE + room words, room drawn from 0 to two words more
**            than the encoding needs (half of the time within the last few
**            words before the group array ends).  The buffer is followed by
**            128 guard bytes the xdr_buf does not own.
** Would catch: a field stored before the reservation that covers it; a
**            reservation whose failure is ignored; 0 returned for a truncated
**            credential; -EMSGSIZE returned although everything fits
** Artifact risk: a short buffer is NOT reachable through call_allocate() in
**            v7.4-rc2: rq_callsize is at least RPC_CALLHDRSIZE + 2 * au_cslack
**            = 80 words and the largest credential needs 47
**            (test_unx_marshal_wire.c checks that side).  This test holds the
**            function to the xdr_stream API contract and to its own -EMSGSIZE
**            path; a failure here is a robustness finding (the bound depends
**            on a size computed in another file), not a reachable overrun.
**            The xdr_stream is the linear model in shim/linux/sunrpc/xdr.h. */

#include "common.h"

#define GUARD_BYTES 128

static void prop_marshal_short_buf (hegel_testcase *tc)
{
  struct unx_env env;
  struct unx_wire w;
  struct user_namespace ns_storage, *ns;
  struct rpc_cred *rc;
  struct cred *c;
  u8 model[UNX_MODEL_MAX];
  size_t mlen, mwords, total, dirty;
  int room_words, ngroups;
  char note[200];

  unx_env_init (&env);
  ns = unx_gen_clnt (tc, &env.clnt, &ns_storage);
  c = unx_gen_cred (tc, 0, 24, true, env.clnt.cl_cred != NULL ? ns : NULL);
  ngroups = unx_cred_ngroups (c) > 16 ? 16 : unx_cred_ngroups (c);

  rc = unx_env_lookup (&env, c, 0);
  HEGEL_ASSERT (rc != NULL && !IS_ERR (rc), "lookup_cred failed without an allocation failure");
  env.rqst.rq_cred = rc;

  mlen = unx_model_cred (model, &env.clnt, c, ns);
  mwords = mlen >> 2;

  /* Room for the credential, in words.  The interesting stretch is the end:
  ** the group array followed by the two verifier words. */
  if (hegel_draw_bool (tc)) {
    int lo = (int) mwords - ngroups - 3;

    room_words = hegel_draw_int (tc, lo < 0 ? 0 : lo, (int) mwords);
  } else {
    room_words = hegel_draw_int (tc, 0, (int) mwords + 2);
  }
  total = UNX_HDR_BYTES + ((size_t) room_words << 2);

  snprintf (note, sizeof (note),
            "nodelen %d, %d groups%s, cl_cred %s; credential + verifier need %zu words, "
            "the buffer has room for %d",
            env.clnt.cl_nodelen, unx_cred_ngroups (c),
            c->group_info == NULL ? " (no group_info)" : "",
            env.clnt.cl_cred != NULL ? "set" : "NULL", mwords, room_words);
  hegel_note (tc, note);

  unx_marshal_into (&env, &w, total, GUARD_BYTES);

  /* First: nothing outside the buffer, whatever was returned. */
  dirty = unx_first_not (w.buf + total, GUARD_BYTES, UNX_FILL);
  HEGEL_ASSERT (dirty == GUARD_BYTES,
                "unx_marshal (returning %d) stored at byte %zu past the end of the xdr_buf (%s)",
                w.ret, dirty, note);

  if ((size_t) room_words >= mwords) {
    HEGEL_ASSERT_EQ (w.ret, 0, "the encoding fits but unx_marshal failed (%s)", note);
    HEGEL_ASSERT_EQ (w.xb.len, UNX_HDR_BYTES + mlen, "xdr_buf.len after a successful marshal");
    HEGEL_ASSERT_BYTES_EQ (w.buf + UNX_HDR_BYTES, model, mlen,
                           "credential + verifier against the RFC 5531 model");
  } else {
    HEGEL_ASSERT_EQ (w.ret, -EMSGSIZE,
                     "the encoding does not fit but unx_marshal did not fail (%s)", note);
    HEGEL_ASSERT_LE (w.xb.len, total, "xdr_buf.len exceeds the buffer after a failed marshal");
  }
  dirty = unx_first_not (w.buf, UNX_HDR_BYTES, UNX_HDR);
  HEGEL_ASSERT_EQ (dirty, UNX_HDR_BYTES, "the fixed call header was overwritten at byte %zu",
                   dirty);

  rc->cr_ops->crdestroy (rc);
  free (w.buf);
  unx_env_fini (&env);
  unx_cred_free_groups (c);
}

int main (void)
{
  hegel_run_test_n (prop_marshal_short_buf, 3000);
  return 0;
}
