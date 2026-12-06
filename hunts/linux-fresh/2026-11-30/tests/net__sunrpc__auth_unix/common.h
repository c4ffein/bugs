/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* common.h — shared by every test of net/sunrpc/auth_unix.c (Linux v7.4-rc2).
**
** Includes the kernel file itself (path from the Makefile), so its static
** functions and its static state (unix_auth, unix_credops, unix_pool) are
** the ones under test, built with the sanitizers.  Then: the environment a
** credential op runs in (an rpc_task with its client and request), the
** generators (credentials, group lists, clients, user namespaces), a
** byte-at-a-time model of the AUTH_SYS call credential, and a driver that
** marshals as rpc_xdr_encode () + rpc_encode_header () do.
**
** Configuration: CONFIG_SUNRPC_DEBUG off (it only defines RPCDBG_FACILITY);
** 64-bit little-endian. */

#ifndef UNX_COMMON_H
#define UNX_COMMON_H

#include "hegel_c.h"
#include "kshim.h"

#include <linux/cred.h>
#include <linux/sunrpc/clnt.h>
#include <linux/sunrpc/auth.h>
#include <linux/sunrpc/xdr.h>
#include "sunrpc_auth_standins.h"

#ifndef KSRC_AUTH_UNIX_C
#error "build with the module Makefile: it defines KSRC_AUTH_UNIX_C"
#endif
#include KSRC_AUTH_UNIX_C

/* ---- environment ---- */

struct unx_env {
  struct rpc_auth *auth;   /* the AUTH_UNIX rpc_auth, from authunix_ops.create */
  struct rpc_clnt  clnt;
  struct rpc_rqst  rqst;
  struct rpc_task  task;   /* tk_client = &clnt, tk_rqstp = &rqst */
};

static void unx_env_init (struct unx_env *env)
{
  int err;

  memset (env, 0, sizeof (*env));
  kshim_fail_next = 0;
  err = rpc_init_authunix ();
  HEGEL_ASSERT (err == 0, "harness: rpc_init_authunix returned %d", err);
  env->auth = authunix_ops.create (NULL, NULL);
  HEGEL_ASSERT (env->auth == &unix_auth, "harness: create did not return unix_auth");
  env->task.tk_client = &env->clnt;
  env->task.tk_rqstp = &env->rqst;
}

static void unx_env_fini (struct unx_env *env)
{
  (void) env;
  kshim_rcu_run ();
  rpc_destroy_authunix ();
  unix_pool = NULL;
}

/* rpcauth_lookupcred (): an auth_cred for @c, then the flavor's lookup_cred. */
static struct rpc_cred *unx_env_lookup (struct unx_env *env, const struct cred *c, int flags)
{
  struct auth_cred acred;

  memset (&acred, 0, sizeof (acred));
  acred.cred = c;
  return env->auth->au_ops->lookup_cred (env->auth, &acred, flags);
}

/* ---- generators ---- */

/* Ids worth meeting: both ends, the overflow id and its neighbours, the
** 16-bit and 31-bit edges.  0xffffffff is the invalid id: a struct cred never
** holds it, so no generator produces it. */
static const u32 unx_edge_ids[] = {
  0u, 1u, 99u, 65533u, 65534u, 65535u, 65536u, 0x7fffffffu, 0x80000000u, 0xfffffffeu,
};
#define UNX_N_EDGE_IDS ((int) (sizeof (unx_edge_ids) / sizeof (unx_edge_ids[0])))

/* An id: anywhere, an edge, or (with @map) inside or just past the map's
** extent of kernel ids, so that mapped ids are as common as unmapped ones. */
static u32 unx_gen_id (hegel_testcase *tc, const struct kshim_idmap *map)
{
  int kind = hegel_draw_int (tc, 0, map != NULL ? 2 : 1);

  if (kind == 0)
    return (u32) hegel_draw_u64 (tc, 0, 0xfffffffeull);
  if (kind == 1)
    return unx_edge_ids[hegel_draw_int (tc, 0, UNX_N_EDGE_IDS - 1)];
  {
    uint64_t room = 0xfffffffeull - map->lower_first;
    uint64_t span = (uint64_t) map->count + 2;

    if (span > room)
      span = room;
    return map->lower_first + (u32) hegel_draw_u64 (tc, 0, span);
  }
}

/* One extent, always with first + count and lower_first + count below 2^32
** and lower_first <= 0xfffffffe. */
static void unx_gen_idmap (hegel_testcase *tc, struct kshim_idmap *map)
{
  switch (hegel_draw_int (tc, 0, 2)) {
  case 0:   /* identity, as init_user_ns */
    map->first = 0;
    map->lower_first = 0;
    map->count = 0xffffffffu;
    break;
  case 1:   /* a container: ns ids 0..65535 on a range of host ids */
    map->first = 0;
    map->lower_first = (u32) hegel_draw_u64 (tc, 1, 2000000);
    map->count = 65536;
    break;
  default:
    map->first = (u32) hegel_draw_u64 (tc, 0, 100000);
    map->lower_first = (u32) hegel_draw_u64 (tc, 0, 1000000);
    map->count = (u32) hegel_draw_u64 (tc, 1, 100000);
    break;
  }
}

/* A group list of exactly its size (malloc: ASan sees a read past gid[n-1]). */
static struct group_info *unx_groups_alloc (int n)
{
  struct group_info *gi = malloc (sizeof (*gi) + (size_t) n * sizeof (kgid_t));

  if (gi == NULL)
    abort ();
  refcount_set (&gi->usage, 1);
  gi->ngroups = n;
  return gi;
}

/* The kernel keeps group lists sorted (set_groups () -> groups_sort ()). */
static void unx_groups_sort (struct group_info *gi)
{
  int i, j;

  for (i = 1; i < gi->ngroups; i++) {
    kgid_t v = gi->gid[i];

    for (j = i; j > 0 && gi->gid[j - 1].val > v.val; j--)
      gi->gid[j] = gi->gid[j - 1];
    gi->gid[j] = v;
  }
}

/* A count in [min_n, max_n], half of the time next to UNX_NGROUPS (16). */
static int unx_gen_ngroups (hegel_testcase *tc, int min_n, int max_n)
{
  int lo = min_n > 14 ? min_n : 14;
  int hi = max_n < 18 ? max_n : 18;

  if (lo <= hi && hegel_draw_bool (tc))
    return hegel_draw_int (tc, lo, hi);
  return hegel_draw_int (tc, min_n, max_n);
}

static struct group_info *unx_gen_groups (hegel_testcase *tc, int min_n, int max_n,
                                          const struct kshim_idmap *map)
{
  int n = unx_gen_ngroups (tc, min_n, max_n);
  struct group_info *gi = unx_groups_alloc (n);
  int i;

  hegel_start_span (tc, HEGEL_SPAN_LIST);
  for (i = 0; i < n; i++)
    gi->gid[i].val = unx_gen_id (tc, map);
  hegel_stop_span (tc, 0);
  unx_groups_sort (gi);
  return gi;
}

/* A struct cred as the RPC client sees one: fsuid, fsgid, a sorted group
** list of min_groups..max_groups entries.  With @allow_null_groups (and
** min_groups == 0) one credential in ten has no group_info at all: the
** kernel always attaches one, but both unx_match and unx_marshal test for
** NULL and treat it as an empty list.  @ns, when given, steers ids toward
** its extents.  The test holds the one reference (usage == 1). */
static struct cred *unx_gen_cred (hegel_testcase *tc, int min_groups, int max_groups,
                                  bool allow_null_groups, const struct user_namespace *ns)
{
  struct cred *c = hegel_alloc (tc, sizeof (*c));

  refcount_set (&c->usage, 1);
  c->user_ns = &init_user_ns;
  c->fsuid.val = unx_gen_id (tc, ns != NULL ? &ns->uid_map : NULL);
  c->fsgid.val = unx_gen_id (tc, ns != NULL ? &ns->gid_map : NULL);
  if (allow_null_groups && min_groups == 0 && hegel_draw_int (tc, 0, 9) == 0)
    c->group_info = NULL;
  else
    c->group_info = unx_gen_groups (tc, min_groups, max_groups,
                                    ns != NULL ? &ns->gid_map : NULL);
  return c;
}

static void unx_cred_free_groups (struct cred *c)
{
  free (c->group_info);
  c->group_info = NULL;
}

static int unx_cred_ngroups (const struct cred *c)
{
  return c->group_info != NULL ? c->group_info->ngroups : 0;
}

/* The client: a node name of 0..UNX_MAXNODENAME printable bytes (what
** rpc_clnt_set_nodename () leaves: a NUL-terminated copy of the UTS node
** name, cl_nodelen its length), and either no cl_cred or one living in a
** drawn user namespace (stored in *ns_storage).  Returns the namespace the
** credential must be expressed in: the client cred's, else init_user_ns. */
static struct user_namespace *unx_gen_clnt (hegel_testcase *tc, struct rpc_clnt *clnt,
                                            struct user_namespace *ns_storage)
{
  static const int edge_len[] = { 0, 1, 2, 3, 4, 5, 63, 64 };
  int len, i;

  if (hegel_draw_bool (tc))
    len = edge_len[hegel_draw_int (tc, 0, 7)];
  else
    len = hegel_draw_int (tc, 0, UNX_MAXNODENAME);
  for (i = 0; i < len; i++)
    clnt->cl_nodename[i] = (char) hegel_draw_int (tc, 0x21, 0x7e);
  clnt->cl_nodename[len] = '\0';
  clnt->cl_nodelen = len;

  if (hegel_draw_bool (tc)) {
    struct cred *cc = hegel_alloc (tc, sizeof (*cc));

    unx_gen_idmap (tc, &ns_storage->uid_map);
    unx_gen_idmap (tc, &ns_storage->gid_map);
    refcount_set (&cc->usage, 1);
    cc->user_ns = ns_storage;
    clnt->cl_cred = cc;
    return ns_storage;
  }
  clnt->cl_cred = NULL;
  return &init_user_ns;
}

/* ---- the model: RFC 5531 call credential and verifier, byte by byte ----
**
**   opaque_auth cred { flavor = AUTH_SYS (1); opaque body<400> = authsys_parms }
**   authsys_parms { unsigned stamp; string machinename<255>; unsigned uid;
**                   unsigned gid; unsigned gids<16>; }
**   opaque_auth verf { flavor = AUTH_NONE (0); opaque body<400> = empty }
**
** Linux sends stamp 0 and at most the first 16 supplementary groups. */

#define UNX_MODEL_MAX 256   /* 8 + (4 + 4 + 64 + 12 + 64) + 8 = 164 at most */

static size_t unx_put32 (u8 *out, size_t off, u32 v)
{
  out[off + 0] = (u8) (v >> 24);
  out[off + 1] = (u8) (v >> 16);
  out[off + 2] = (u8) (v >> 8);
  out[off + 3] = (u8) v;
  return off + 4;
}

static u32 unx_get32 (const u8 *in)
{
  return ((u32) in[0] << 24) | ((u32) in[1] << 16) | ((u32) in[2] << 8) | (u32) in[3];
}

static size_t unx_model_cred (u8 *out, const struct rpc_clnt *clnt, const struct cred *c,
                              struct user_namespace *ns)
{
  size_t namelen = (size_t) clnt->cl_nodelen;
  size_t pad = (4 - namelen % 4) % 4;
  int n = unx_cred_ngroups (c);
  size_t off = 0, k;
  int i;

  if (n > 16)
    n = 16;
  off = unx_put32 (out, off, 1);
  off = unx_put32 (out, off, (u32) (4 + 4 + namelen + pad + 4 + 4 + 4 + 4 * (size_t) n));
  off = unx_put32 (out, off, 0);
  off = unx_put32 (out, off, (u32) namelen);
  for (k = 0; k < namelen; k++)
    out[off++] = (u8) clnt->cl_nodename[k];
  for (k = 0; k < pad; k++)
    out[off++] = 0;
  off = unx_put32 (out, off, from_kuid_munged (ns, c->fsuid));
  off = unx_put32 (out, off, from_kgid_munged (ns, c->fsgid));
  off = unx_put32 (out, off, (u32) n);
  for (i = 0; i < n; i++)
    off = unx_put32 (out, off, from_kgid_munged (ns, c->group_info->gid[i]));
  off = unx_put32 (out, off, 0);
  off = unx_put32 (out, off, 0);
  return off;
}

/* ---- marshalling as the RPC client does ---- */

#define UNX_FILL 0xA5   /* every byte of the buffer before the call */
#define UNX_HDR  0x5C   /* the six fixed call-header words */
#define UNX_HDR_BYTES ((size_t) RPC_CALLHDRSIZE << 2)

struct unx_wire {
  u8 *              buf;     /* malloc (total + guard) */
  size_t            total;   /* bytes the xdr_buf owns */
  size_t            guard;   /* bytes after them the stream must never touch */
  struct xdr_buf    xb;
  struct xdr_stream xdr;
  int               ret;     /* what crmarshal returned */
};

/* rpc_xdr_encode (): xdr_buf_init over the call buffer, head length 0,
** xdr_init_encode; rpc_encode_header (): reserve and fill RPC_CALLHDRSIZE
** words, then rpcauth_marshcred () = rq_cred->cr_ops->crmarshal.
** @total is a multiple of 4 and at least UNX_HDR_BYTES (rq_callsize is a
** word count shifted by 2 and includes RPC_CALLHDRSIZE). */
static void unx_marshal_into (struct unx_env *env, struct unx_wire *w, size_t total,
                              size_t guard)
{
  __be32 *hdr;

  w->total = total;
  w->guard = guard;
  w->buf = malloc (total + guard);
  if (w->buf == NULL)
    abort ();
  memset (w->buf, UNX_FILL, total + guard);
  xdr_buf_init (&w->xb, w->buf, total);
  w->xb.head[0].iov_len = 0;
  xdr_init_encode (&w->xdr, &w->xb, (__be32 *) w->buf, &env->rqst);
  hdr = xdr_reserve_space (&w->xdr, UNX_HDR_BYTES);
  HEGEL_ASSERT (hdr != NULL, "harness: no room for the fixed call header in %zu bytes", total);
  memset (hdr, UNX_HDR, UNX_HDR_BYTES);
  w->ret = env->rqst.rq_cred->cr_ops->crmarshal (&env->task, &w->xdr);
}

/* Index of the first byte of p[0..n) that is not @fill, or n. */
static size_t unx_first_not (const u8 *p, size_t n, u8 fill)
{
  size_t i;

  for (i = 0; i < n; i++)
    if (p[i] != fill)
      return i;
  return n;
}

/* The call buffer call_allocate () sizes for this auth and a procedure with
** @p_arglen argument words, in bytes (net/sunrpc/clnt.c:1925). */
static size_t unx_callsize (const struct rpc_auth *auth, unsigned int p_arglen)
{
  return ((size_t) RPC_CALLHDRSIZE + ((size_t) auth->au_cslack << 1) + p_arglen) << 2;
}

/* ---- unx_match against the wire (shared by two tests) ---- */

/* A second credential related to @a: the same struct cred, an equal copy,
** or a copy with one thing changed. */
static struct cred *unx_cred_variant (hegel_testcase *tc, struct cred *a)
{
  int kind = hegel_draw_int (tc, 0, 7);
  int na = unx_cred_ngroups (a);
  int nb = na, i;
  struct cred *b;

  if (kind == 0)
    return a;

  b = hegel_alloc (tc, sizeof (*b));
  refcount_set (&b->usage, 1);
  b->user_ns = a->user_ns;
  b->fsuid = a->fsuid;
  b->fsgid = a->fsgid;
  if (kind == 2)
    b->fsuid.val = unx_gen_id (tc, NULL);
  if (kind == 3)
    b->fsgid.val = unx_gen_id (tc, NULL);
  if (kind == 5)
    nb = na + hegel_draw_int (tc, 1, 8);
  if (kind == 6 && na > 0)
    nb = na - hegel_draw_int (tc, 1, na);

  if (kind == 7 && na == 0) {
    /* an empty list on one side, no group_info on the other */
    b->group_info = a->group_info == NULL ? unx_groups_alloc (0) : NULL;
    return b;
  }
  if (a->group_info == NULL && nb == 0) {
    b->group_info = NULL;
    return b;
  }

  b->group_info = unx_groups_alloc (nb);
  for (i = 0; i < nb && i < na; i++)
    b->group_info->gid[i] = a->group_info->gid[i];
  for (i = na; i < nb; i++) {
    /* appended groups: at or above the last one, so the list stays sorted */
    u32 last = i > 0 ? b->group_info->gid[i - 1].val : 0;
    uint64_t room = 0xfffffffeull - last;

    b->group_info->gid[i].val = last + (u32) hegel_draw_u64 (tc, 0, room < 3 ? room : 3);
  }
  if (kind == 4 && nb > 0) {
    b->group_info->gid[hegel_draw_int (tc, 0, nb - 1)].val = unx_gen_id (tc, NULL);
    unx_groups_sort (b->group_info);
  }
  return b;
}

/* unx_match (acred for B, rpc_cred caching A) must be 1 exactly when A and
** B put the same bytes on the wire through unx_marshal (same client, initial
** user namespace: an identity map, so equal wire ids mean equal kernel ids).
** A's group count is drawn in [min_cached, max_cached]. */
static void unx_prop_match_vs_wire (hegel_testcase *tc, int min_cached, int max_cached)
{
  struct unx_env env;
  struct unx_wire wa, wb;
  struct rpc_cred *rca, *rcb;
  struct auth_cred acred;
  struct cred *a, *b;
  size_t total;
  char note[160];
  bool same;
  int m;

  unx_env_init (&env);
  memcpy (env.clnt.cl_nodename, "client", 7);
  env.clnt.cl_nodelen = 6;
  env.clnt.cl_cred = NULL;

  a = unx_gen_cred (tc, min_cached, max_cached, true, NULL);
  b = unx_cred_variant (tc, a);
  snprintf (note, sizeof (note),
            "cached cred: %d groups%s; current cred: %d groups%s; same struct cred: %d",
            unx_cred_ngroups (a), a->group_info == NULL ? " (no group_info)" : "",
            unx_cred_ngroups (b), b->group_info == NULL ? " (no group_info)" : "", a == b);
  hegel_note (tc, note);

  rca = unx_env_lookup (&env, a, 0);
  HEGEL_ASSERT (!IS_ERR (rca) && rca != NULL, "harness: lookup_cred failed for the cached cred");
  rcb = unx_env_lookup (&env, b, 0);
  HEGEL_ASSERT (!IS_ERR (rcb) && rcb != NULL, "harness: lookup_cred failed for the current cred");

  memset (&acred, 0, sizeof (acred));
  acred.cred = b;
  m = rca->cr_ops->crmatch (&acred, rca, 0);

  total = unx_callsize (env.auth, 0);
  env.rqst.rq_cred = rca;
  unx_marshal_into (&env, &wa, total, 0);
  env.rqst.rq_cred = rcb;
  unx_marshal_into (&env, &wb, total, 0);
  HEGEL_ASSERT (wa.ret == 0 && wb.ret == 0, "harness: marshal failed (%d, %d)", wa.ret, wb.ret);
  same = wa.xb.len == wb.xb.len && memcmp (wa.buf, wb.buf, wa.xb.len) == 0;

  HEGEL_ASSERT (m == 0 || m == 1, "unx_match returned %d, neither 0 nor 1", m);
  HEGEL_ASSERT (m == (int) same,
                "unx_match returned %d but the two credentials marshal to %s bytes (%s)",
                m, same ? "the same" : "different", note);

  rca->cr_ops->crdestroy (rca);
  rcb->cr_ops->crdestroy (rcb);
  free (wa.buf);
  free (wb.buf);
  unx_env_fini (&env);
  if (b != a)
    unx_cred_free_groups (b);
  unx_cred_free_groups (a);
}

#endif /* UNX_COMMON_H */
