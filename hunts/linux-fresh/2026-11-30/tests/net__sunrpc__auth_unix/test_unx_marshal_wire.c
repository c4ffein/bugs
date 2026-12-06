/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/sunrpc/auth_unix.c  unx_marshal() (through unix_credops.crmarshal),
**            unx_lookup_cred() to obtain the rpc_cred
** Property:  in a call buffer sized as call_allocate() sizes it, unx_marshal
**            returns 0 and appends exactly the RFC 5531 AUTH_SYS credential
**            (stamp 0, node name, fsuid, fsgid and the first 16 groups, each
**            id expressed in the client's user namespace) followed by an
**            empty AUTH_NONE verifier; the stream, buf->len and head[0].iov_len
**            all advance by that many bytes and nothing else is written.
** Contract:  RFC 5531 section 8.2 / appendix A (opaque_auth, authsys_parms);
**            net/sunrpc/auth.c:716 kernel-doc of rpcauth_marshcred ("@xdr is
**            updated to point past the verifier, and zero is returned");
**            net/sunrpc/clnt.c:1925 call_allocate (the buffer is
**            RPC_CALLHDRSIZE + 2 * au_cslack + p_arglen words) and :2685
**            rpc_encode_header (six words, then the credential)
** Inputs:    node name 0..64 printable bytes (rpc_clnt_set_nodename caps it
**            at UNX_MAXNODENAME); fsuid/fsgid any valid id; 0..40 sorted
**            groups or no group_info; cl_cred absent (init_user_ns) or in a
**            namespace with one uid extent and one gid extent; p_arglen 0..16
** Would catch: a wrong credential length word; the group count not clamped
**            to 16 or clamped off by one; node-name padding left unzeroed;
**            uid and gid swapped, or mapped through the wrong namespace or
**            the wrong map; au_cslack too small for the largest credential;
**            buf->len out of step with the bytes written
** Artifact risk: the xdr_stream is the linear model in shim/linux/sunrpc/xdr.h
**            (head-only buffer, the layout rpc_xdr_encode builds); the id
**            mapping is the one-extent model in shim/kshim.h, and the expected
**            bytes call the same mapping, so the test checks which namespace,
**            which map and which id are used, not the mapping arithmetic. */

#include "common.h"

static void prop_marshal_wire (hegel_testcase *tc)
{
  struct unx_env env;
  struct unx_wire w;
  struct user_namespace ns_storage, *ns;
  struct rpc_cred *rc;
  struct cred *c;
  u8 model[UNX_MODEL_MAX];
  size_t mlen, total, used, dirty;
  unsigned int p_arglen;
  int usage_before;
  char note[200];

  unx_env_init (&env);
  ns = unx_gen_clnt (tc, &env.clnt, &ns_storage);
  c = unx_gen_cred (tc, 0, 40, true, env.clnt.cl_cred != NULL ? ns : NULL);
  p_arglen = (unsigned int) hegel_draw_int (tc, 0, 16);

  snprintf (note, sizeof (note),
            "nodelen %d, %d groups%s, fsuid %u, fsgid %u, cl_cred %s, p_arglen %u",
            env.clnt.cl_nodelen, unx_cred_ngroups (c),
            c->group_info == NULL ? " (no group_info)" : "",
            (unsigned int) c->fsuid.val, (unsigned int) c->fsgid.val,
            env.clnt.cl_cred != NULL ? "set" : "NULL", p_arglen);
  hegel_note (tc, note);

  rc = unx_env_lookup (&env, c, 0);
  HEGEL_ASSERT (rc != NULL && !IS_ERR (rc), "lookup_cred failed without an allocation failure");
  HEGEL_ASSERT (rc->cr_cred == c, "the rpc_cred does not carry the looked-up struct cred");
  env.rqst.rq_cred = rc;
  usage_before = c->usage.refs;

  mlen = unx_model_cred (model, &env.clnt, c, ns);
  total = unx_callsize (env.auth, p_arglen);
  unx_marshal_into (&env, &w, total, 0);

  HEGEL_ASSERT_EQ (w.ret, 0, "unx_marshal failed in a buffer of %zu bytes; it needs %zu",
                   total, UNX_HDR_BYTES + mlen);

  used = (size_t) ((u8 *) w.xdr.p - w.buf);
  HEGEL_ASSERT_EQ (used, UNX_HDR_BYTES + mlen, "stream position after the verifier");
  HEGEL_ASSERT_EQ (w.xb.len, used, "xdr_buf.len against the stream position");
  HEGEL_ASSERT_EQ (w.xb.head[0].iov_len, used, "head[0].iov_len against the stream position");

  dirty = unx_first_not (w.buf, UNX_HDR_BYTES, UNX_HDR);
  HEGEL_ASSERT_EQ (dirty, UNX_HDR_BYTES, "the fixed call header was overwritten at byte %zu",
                   dirty);
  HEGEL_ASSERT_BYTES_EQ (w.buf + UNX_HDR_BYTES, model, mlen,
                         "credential + verifier against the RFC 5531 model (%s)", note);
  dirty = unx_first_not (w.buf + used, total - used, UNX_FILL);
  HEGEL_ASSERT_EQ (dirty, total - used, "byte %zu after the verifier was written",
                   dirty);

  /* The length word must describe the credential body the server will read:
  ** everything between it and the verifier. */
  HEGEL_ASSERT_EQ (unx_get32 (w.buf + UNX_HDR_BYTES + 4), mlen - 16,
                   "credential length word against the bytes present");

  HEGEL_ASSERT_EQ (c->usage.refs, usage_before, "marshalling changed the cred's refcount");

  rc->cr_ops->crdestroy (rc);
  free (w.buf);
  unx_env_fini (&env);
  HEGEL_ASSERT_EQ (c->usage.refs, 1, "cred references after the rpc_cred was destroyed");
  HEGEL_ASSERT_EQ (kshim_live, 0, "objects still allocated after teardown");
  unx_cred_free_groups (c);
}

int main (void)
{
  hegel_run_test_n (prop_marshal_wire, 2000);
  return 0;
}
