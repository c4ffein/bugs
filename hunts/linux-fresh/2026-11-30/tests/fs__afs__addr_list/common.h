/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Shared by every test of fs/afs/addr_list.c:
**
**   1. the stand-ins for what the file calls outside itself: the AF_RXRPC
**      peer API (a table of fake peers), dns_query(), and
**      afs_extract_vlserver_list();
**   2. the kernel code itself, included so that it is built with the
**      sanitizers: in4_pton() / in6_pton() (net/core/utils.c, through
**      ksrc/inet_pton.inc) and fs/afs/addr_list.c (through the ksrc/
**      symlink; the Makefile explains both);
**   3. what the tests share: an address model, formatters for the text forms
**      afs_parse_text_addrs() reads, generators, and the list invariants.
**
** A test includes "hegel_c.h", then this file, and calls shim_reset () first
** thing in its body.
*/
#ifndef AFS_ADDR_LIST_COMMON_H
#define AFS_ADDR_LIST_COMMON_H

#include "hegel_c.h"
#include "internal.h"                         /* shim/internal.h */
#include "afs_vl_list_standin.h"              /* shim/: the four vl_list.c functions */

/* ====================================================================
** 1. Stand-ins
** ==================================================================== */

/* ---- AF_RXRPC peers ----
**
** rxrpc_kernel_lookup_peer() (net/rxrpc/af_rxrpc.c:274) validates the
** address, then finds or creates THE peer record of a transport address and
** returns it with a reference: the same (family, address, port) always gives
** the same pointer.  Here peers are slots of a static array; the n-th new
** address gets slot shim_peer_slot[n], so a test can make pointer order
** differ from arrival order (peers are slab objects in the kernel: their
** addresses are unrelated to anything). */

struct rxrpc_peer {
  int                   bound;                /* a transport address lives in this slot */
  int                   refs;                 /* references handed out and not put back */
  unsigned long         app_data;
  long                  sets;                 /* rxrpc_kernel_set_peer_data () calls */
  struct sockaddr_rxrpc srx;                  /* as the creating lookup stored it */
};

#define SHIM_NPEERS  256
#define SHIM_SRX_LOG 4

static struct rxrpc_peer     shim_peers[SHIM_NPEERS];
static int                   shim_peer_slot[SHIM_NPEERS];
static int                   shim_peers_bound;
static long                  shim_lookup_calls;        /* valid lookups since shim_reset () */
static long                  shim_lookup_fail_at = -1; /* the one (0-based) that fails; -1: none */
static int                   shim_lookup_fail_err = -ENOMEM;
static int                   shim_lookup_scribble;     /* nonzero: fill *srx with it on return */
static struct sockaddr_rxrpc shim_srx_log[SHIM_SRX_LOG]; /* first addresses, as passed in */
static int                   shim_srx_logged;

/* net/rxrpc/peer_object.c:80, rxrpc_peer_cmp_key (): what makes two
** addresses the same peer. */
static int
shim_srx_same_peer (const struct sockaddr_rxrpc * a, const struct sockaddr_rxrpc * b)
{
  if (a->transport_type != b->transport_type || a->transport_len != b->transport_len ||
      a->transport.family != b->transport.family)
    return (0);
  if (a->transport.family == AF_INET)
    return (a->transport.sin.sin_port == b->transport.sin.sin_port &&
            memcmp (&a->transport.sin.sin_addr, &b->transport.sin.sin_addr, 4) == 0);
  return (a->transport.sin6.sin6_port == b->transport.sin6.sin6_port &&
          memcmp (&a->transport.sin6.sin6_addr, &b->transport.sin6.sin6_addr, 16) == 0);
}

struct rxrpc_peer * rxrpc_kernel_lookup_peer (struct socket * sock, struct sockaddr_rxrpc * srx,
                                              gfp_t gfp);
void                rxrpc_kernel_put_peer (struct rxrpc_peer * peer);
unsigned long       rxrpc_kernel_set_peer_data (struct rxrpc_peer * peer, unsigned long app_data);

SHIM_NOINLINE
struct rxrpc_peer *
rxrpc_kernel_lookup_peer (struct socket * sock, struct sockaddr_rxrpc * srx, gfp_t gfp)
{
  struct rxrpc_peer * peer = NULL;
  size_t              tail = sizeof (*srx);
  int                 i;

  if (shim_srx_logged < SHIM_SRX_LOG)
    memcpy (&shim_srx_log[shim_srx_logged ++], srx, sizeof (*srx));

  /* net/rxrpc/af_rxrpc.c:77, rxrpc_validate_address () */
  if (srx->srx_family != AF_RXRPC)
    return (ERR_PTR (-EAFNOSUPPORT));
  if (srx->transport_type != SOCK_DGRAM)
    return (ERR_PTR (-ESOCKTNOSUPPORT));
  if (srx->transport_len < sizeof (unsigned short) ||
      srx->transport_len > sizeof (*srx) - offsetof (struct sockaddr_rxrpc, transport))
    return (ERR_PTR (-EINVAL));
  switch (srx->transport.family) {
    case AF_INET :
      if (srx->transport_len < sizeof (struct sockaddr_in))
        return (ERR_PTR (-EINVAL));
      tail = offsetof (struct sockaddr_rxrpc, transport) + offsetof (struct sockaddr_in, __pad);
      break;
    case AF_INET6 :
      if (srx->transport_len < sizeof (struct sockaddr_in6))
        return (ERR_PTR (-EINVAL));
      tail = offsetof (struct sockaddr_rxrpc, transport) + sizeof (struct sockaddr_in6);
      break;
    default :
      return (ERR_PTR (-EAFNOSUPPORT));
  }
  if (tail < sizeof (*srx))                   /* IPv4: the bytes past the address are zeroed */
    memset ((char *) srx + tail, 0, sizeof (*srx) - tail);

  if (shim_lookup_calls ++ == shim_lookup_fail_at)
    return (ERR_PTR (shim_lookup_fail_err));

  for (i = 0; i < shim_peers_bound; i ++) {
    struct rxrpc_peer * cand = &shim_peers[shim_peer_slot[i]];

    if (shim_srx_same_peer (&cand->srx, srx)) {
      peer = cand;
      break;
    }
  }
  if (peer == NULL) {
    if (shim_peers_bound >= SHIM_NPEERS)
      hegel_health_fail ("shim: more distinct peers than SHIM_NPEERS");
    peer = &shim_peers[shim_peer_slot[shim_peers_bound ++]];
    peer->bound = 1;
    memcpy (&peer->srx, srx, sizeof (*srx));  /* peer_object.c:295 */
  }
  peer->refs ++;
  if (shim_lookup_scribble != 0)
    memset (srx, shim_lookup_scribble, sizeof (*srx));
  return (peer);
}

/* net/rxrpc/peer_object.c:434: a NULL peer is ignored. */
void
rxrpc_kernel_put_peer (struct rxrpc_peer * peer)
{
  if (peer == NULL)
    return;
  if (peer->refs <= 0)
    hegel_fail ("rxrpc_kernel_put_peer: more puts than references on a peer");
  peer->refs --;
}

/* net/rxrpc/peer_object.c:542: an exchange. */
unsigned long
rxrpc_kernel_set_peer_data (struct rxrpc_peer * peer, unsigned long app_data)
{
  unsigned long       old = peer->app_data;

  peer->app_data = app_data;
  peer->sets ++;
  return (old);
}

static long
shim_peer_refs (void)
{
  long                sum = 0;
  int                 i;

  for (i = 0; i < SHIM_NPEERS; i ++)
    sum += shim_peers[i].refs;
  return (sum);
}

static int
shim_peer_is_ours (const struct rxrpc_peer * peer)
{
  uintptr_t           p  = (uintptr_t) peer;
  uintptr_t           lo = (uintptr_t) &shim_peers[0];
  uintptr_t           hi = (uintptr_t) &shim_peers[SHIM_NPEERS];

  return (p >= lo && p < hi && (p - lo) % sizeof (shim_peers[0]) == 0);
}

/* ---- dns_query () (net/dns_resolver/dns_query.c:63) ----
**
** On success the real one returns the payload length and hands back a
** kmemdup_nul() copy of the payload (dns_query.c:121: NUL-terminated, the
** caller frees it) and the key's expiry.  Scripted by the test. */

static int          shim_dns_err;             /* < 0: dns_query () fails with it */
static const char * shim_dns_payload = "";
static size_t       shim_dns_len;
static time64_t     shim_dns_expiry;
static long         shim_dns_calls;
static char         shim_dns_type[16];
static char         shim_dns_options[16];
static size_t       shim_dns_namelen;
static int          shim_dns_invalidate;

int
dns_query (struct net * net, const char * type, const char * name, size_t namelen,
           const char * options, char ** _result, time64_t * _expiry, bool invalidate)
{
  shim_dns_calls ++;
  snprintf (shim_dns_type, sizeof (shim_dns_type), "%s", type ? type : "(null)");
  snprintf (shim_dns_options, sizeof (shim_dns_options), "%s", options ? options : "(null)");
  shim_dns_namelen    = namelen;
  shim_dns_invalidate = invalidate;
  if (shim_dns_err < 0)
    return (shim_dns_err);
  if (_result != NULL) {
    char *              copy = kmalloc (shim_dns_len + 1, GFP_KERNEL);

    if (copy == NULL)
      return (-ENOMEM);
    memcpy (copy, shim_dns_payload, shim_dns_len);
    copy[shim_dns_len] = '\0';
    *_result = copy;
  }
  if (_expiry != NULL)
    *_expiry = shim_dns_expiry;
  return ((int) shim_dns_len);
}

/* ---- afs_extract_vlserver_list () (fs/afs/vl_list.c:160) ----
**
** The binary DNS payload parser: another file's job.  Here it records that
** it was called, with what, and returns an empty list or an error. */

static long         shim_extract_calls;
static size_t       shim_extract_len;
static int          shim_extract_first = -1;  /* first payload byte seen */
static int          shim_extract_err;         /* < 0: returned as ERR_PTR */

struct afs_vlserver_list *
afs_extract_vlserver_list (struct afs_cell * cell, const void * buffer, size_t buffer_size)
{
  struct afs_vlserver_list * vllist;

  shim_extract_calls ++;
  shim_extract_len   = buffer_size;
  shim_extract_first = buffer_size > 0 ? *(const unsigned char *) buffer : -1;
  if (shim_extract_err < 0)
    return (ERR_PTR (shim_extract_err));
  vllist = afs_alloc_vlserver_list (0);
  return (vllist != NULL ? vllist : ERR_PTR (-ENOMEM));
}

/* ---- every counter back to its start: first statement of a test body ---- */

static void
shim_reset (void)
{
  int                 i;

  memset (shim_peers, 0, sizeof (shim_peers));
  for (i = 0; i < SHIM_NPEERS; i ++)
    shim_peer_slot[i] = i;
  shim_peers_bound     = 0;
  shim_lookup_calls    = 0;
  shim_lookup_fail_at  = -1;
  shim_lookup_fail_err = -ENOMEM;
  shim_lookup_scribble = 0;
  shim_srx_logged      = 0;
  memset (shim_srx_log, 0, sizeof (shim_srx_log));

  shim_alloc_calls   = 0;
  shim_alloc_fail_at = -1;
  shim_rcu_queued    = 0;
  shim_pr_err_calls  = 0;

  shim_dns_err       = 0;
  shim_dns_payload   = "";
  shim_dns_len       = 0;
  shim_dns_expiry    = 0;
  shim_dns_calls     = 0;
  shim_extract_calls = 0;
  shim_extract_len   = 0;
  shim_extract_first = -1;
  shim_extract_err   = 0;
}

/* ====================================================================
** 2. The kernel code
** ==================================================================== */

#include "ksrc/inet_pton.inc"                 /* net/core/utils.c: in4_pton (), in6_pton () */
#include "ksrc/addr_list.c"                   /* fs/afs/addr_list.c, the file under test */

/* ====================================================================
** 3. Shared by the tests
** ==================================================================== */

static struct afs_net t_net;                  /* socket NULL: the stand-in ignores it */

/* One transport address, as the test means it. */
struct t_addr {
  int                 v6;                     /* 0: IPv4 in a[0..3]; 1: IPv6 in a[0..15] */
  unsigned char       a[16];                  /* network byte order */
  unsigned            port;                   /* host order, 0..65535 */
};

static int
t_addr_eq (const struct t_addr * x, const struct t_addr * y)
{
  return (x->v6 == y->v6 && x->port == y->port &&
          memcmp (x->a, y->a, x->v6 ? 16 : 4) == 0);
}

/* Is `peer` the peer of `want`?  Reads the sockaddr the kernel code built,
** byte by byte: no htons () on this side. */
static int
t_peer_is (const struct rxrpc_peer * peer, const struct t_addr * want)
{
  const struct sockaddr_rxrpc * srx = &peer->srx;
  const unsigned char *         port;

  if (! peer->bound)
    return (0);
  if (want->v6) {
    port = (const unsigned char *) &srx->transport.sin6.sin6_port;
    return (srx->transport.family == AF_INET6 &&
            port[0] == (want->port >> 8) && port[1] == (want->port & 0xff) &&
            memcmp (&srx->transport.sin6.sin6_addr, want->a, 16) == 0);
  }
  port = (const unsigned char *) &srx->transport.sin.sin_port;
  return (srx->transport.family == AF_INET &&
          port[0] == (want->port >> 8) && port[1] == (want->port & 0xff) &&
          memcmp (&srx->transport.sin.sin_addr, want->a, 4) == 0);
}

/* Add `a` to a model list the way a list of capacity `cap` takes it: once,
** and only while there is room (afs_merge_fs_addr4/6 return 0 on a full
** list, addr_list.c:290 and :334). */
static void
t_model_add (struct t_addr * model, int * nmodel, int cap, const struct t_addr * a)
{
  int                 i;

  if (*nmodel >= cap)
    return;
  for (i = 0; i < *nmodel; i ++)
    if (t_addr_eq (&model[i], a))
      return;
  model[(*nmodel) ++] = *a;
}

/* The invariants of an address list, and its contents against a model:
**   nr_ipv4 <= nr_addrs <= max_addrs;
**   addrs[0 .. nr_ipv4) are IPv4 peers, addrs[nr_ipv4 .. nr_addrs) IPv6;
**   each of the two runs is in strictly ascending peer-pointer order (so no
**   peer twice): what afs_merge_fs_addr4/6 build, addr_list.c:304-320;
**   with refs >= 0: every listed peer holds that many references;
**   with want != NULL: exactly the addresses of want[0 .. nwant), each once. */
static void
t_check_alist (const struct afs_addr_list * alist, const struct t_addr * want, int nwant,
               int refs, const char * when)
{
  int                 i;
  int                 j;

  HEGEL_ASSERT_LE ((int) alist->nr_addrs, (int) alist->max_addrs, "%s", when);
  HEGEL_ASSERT_LE ((int) alist->nr_ipv4, (int) alist->nr_addrs, "%s", when);
  for (i = 0; i < alist->nr_addrs; i ++) {
    const struct rxrpc_peer * peer = alist->addrs[i].peer;
    int                       family = (i < alist->nr_ipv4) ? AF_INET : AF_INET6;

    HEGEL_ASSERT (shim_peer_is_ours (peer) && peer->bound,
                  "%s: addrs[%d].peer is not a peer rxrpc handed out", when, i);
    HEGEL_ASSERT (peer->srx.transport.family == family,
                  "%s: addrs[%d] has family %d in the %s part of the list (nr_ipv4=%d)",
                  when, i, (int) peer->srx.transport.family,
                  family == AF_INET ? "IPv4" : "IPv6", (int) alist->nr_ipv4);
    if (i > 0 && i != alist->nr_ipv4)
      HEGEL_ASSERT (alist->addrs[i - 1].peer < peer,
                    "%s: addrs[%d] and addrs[%d] are not in ascending peer order (or equal)",
                    when, i - 1, i);
    if (refs >= 0)
      HEGEL_ASSERT (peer->refs == refs, "%s: the peer in addrs[%d] holds %d references, not %d",
                    when, i, peer->refs, refs);
  }
  if (want == NULL)                           /* invariants only */
    return;
  HEGEL_ASSERT_EQ ((int) alist->nr_addrs, nwant, "%s", when);
  for (j = 0; j < nwant; j ++) {
    int                 found = 0;

    for (i = 0; i < alist->nr_addrs; i ++)
      found += t_peer_is (alist->addrs[i].peer, &want[j]);
    HEGEL_ASSERT (found == 1,
                  "%s: expected address #%d (%s, port %u) is in the list %d times",
                  when, j, want[j].v6 ? "IPv6" : "IPv4", want[j].port, found);
  }
}

/* A grace period, then: nothing allocated by the kernel code is left, and
** no peer reference is held. */
static void
t_assert_all_released (const char * when)
{
  shim_rcu_drain ();
  HEGEL_ASSERT_EQ (shim_live, 0L, "blocks still allocated %s", when);
  HEGEL_ASSERT_EQ (shim_peer_refs (), 0L, "peer references still held %s", when);
}

/* ---- text forms ---- */

static int
t_fmt_v4 (char * out, const unsigned char * a)
{
  return (sprintf (out, "%u.%u.%u.%u", (unsigned) a[0], (unsigned) a[1], (unsigned) a[2],
                   (unsigned) a[3]));
}

#define T_V6_COMPRESS 1                       /* "::" for the first longest run of zero groups */
#define T_V6_PAD      2                       /* groups as %04X, else %x */
#define T_V6_V4TAIL   4                       /* the last 32 bits as a dotted quad */

/* An IPv6 address in one of the spellings in6_pton () reads (net/core/
** utils.c:185): eight groups, or "::" standing for one run of zero groups
** (a run of one included, at either end included), or six groups and a
** dotted quad.  At most 45 characters. */
static int
t_fmt_v6 (char * out, const unsigned char * a, int style)
{
  unsigned            g[8];
  int                 nhex    = (style & T_V6_V4TAIL) ? 6 : 8;
  int                 run_at  = -1;
  int                 run_len = 0;
  int                 n       = 0;
  int                 i;

  for (i = 0; i < 8; i ++)
    g[i] = ((unsigned) a[2 * i] << 8) | a[2 * i + 1];
  if (style & T_V6_COMPRESS) {
    for (i = 0; i < nhex; i ++) {
      int                 len = 0;

      while (i + len < nhex && g[i + len] == 0)
        len ++;
      if (len > run_len) {
        run_at  = i;
        run_len = len;
      }
      if (len > 0)
        i += len - 1;
    }
  }
  for (i = 0; i < nhex; i ++) {
    if (i == run_at) {
      n += sprintf (out + n, "::");
      i += run_len - 1;
      continue;
    }
    if (i > 0 && i != run_at + run_len)
      out[n ++] = ':';
    n += sprintf (out + n, (style & T_V6_PAD) ? "%04X" : "%x", g[i]);
  }
  if (style & T_V6_V4TAIL) {
    if (run_at < 0 || run_at + run_len != nhex)
      out[n ++] = ':';
    n += t_fmt_v4 (out + n, a + 12);
  }
  out[n] = '\0';
  return (n);
}

/* One element of an address list in text form: ADDR, [ADDR], ADDR+PORT or
** [ADDR]+PORT (addr_list.c:166-217). */
struct t_tok {
  struct t_addr       addr;                   /* addr.port: the port in effect */
  int                 bracket;
  int                 has_port;               /* "+port" is written out */
  int                 v6_style;               /* T_V6_* bits */
};

#define T_TOK_MAX 64                          /* 1 + 45 + 1 + 1 + 5, and room */

static int
t_fmt_tok (char * out, const struct t_tok * t)
{
  int                 n = 0;

  if (t->bracket)
    out[n ++] = '[';
  n += t->addr.v6 ? t_fmt_v6 (out + n, t->addr.a, t->v6_style) : t_fmt_v4 (out + n, t->addr.a);
  if (t->bracket)
    out[n ++] = ']';
  if (t->has_port)
    n += sprintf (out + n, "+%u", t->addr.port);
  out[n] = '\0';
  return (n);
}

/* Draw one element.  `family`: 0 IPv4, 1 IPv6, -1 either.  `bare_v6`: an
** IPv6 address may go without brackets (only where ':' is not the list
** delimiter).  With earlier elements in prev[], sometimes repeat one of
** their addresses (same port in effect), in a fresh spelling: the parser
** must fold duplicates.  `dup_one_in`: how often (one element in that many;
** 0: never). */
static void
t_gen_tok (hegel_testcase * tc, struct t_tok * t, int family, int bare_v6,
           unsigned default_port, const struct t_tok * prev, int nprev, int dup_one_in)
{
  int                 i;

  memset (t, 0, sizeof (*t));
  hegel_start_span (tc, HEGEL_SPAN_TUPLE);
  if (nprev > 0 && family < 0 && dup_one_in > 0 &&
      hegel_draw_int (tc, 0, dup_one_in - 1) == dup_one_in - 1) {
    t->addr     = prev[hegel_draw_int (tc, 0, nprev - 1)].addr;
    t->has_port = (t->addr.port != default_port) ? 1 : hegel_draw_bool (tc);
  }
  else {
    t->addr.v6 = (family < 0) ? hegel_draw_bool (tc) : family;
    if (t->addr.v6) {
      for (i = 0; i < 8; i ++) {              /* zero groups often: "::" needs them */
        unsigned            g = hegel_draw_bool (tc) ? 0 : (unsigned) hegel_draw_int (tc, 0, 0xffff);

        t->addr.a[2 * i]     = (unsigned char) (g >> 8);
        t->addr.a[2 * i + 1] = (unsigned char) (g & 0xff);
      }
    }
    else {
      for (i = 0; i < 4; i ++)
        t->addr.a[i] = (unsigned char) hegel_draw_int (tc, 0, 255);
    }
    t->has_port  = hegel_draw_bool (tc);
    t->addr.port = t->has_port ? (unsigned) hegel_draw_int (tc, 0, 65535) : default_port;
  }
  t->bracket  = (t->addr.v6 && ! bare_v6) ? 1 : hegel_draw_bool (tc);
  t->v6_style = t->addr.v6 ? hegel_draw_int (tc, 0, 7) : 0;
  hegel_stop_span (tc, 0);
}

/* The text as the callers hand it over: exactly len bytes and a NUL after
** them (cell.c:181 passes strlen (); dns_query.c:121 is kmemdup_nul ()), in
** a heap block of exactly len + 1 bytes, so ASan sees any read past the NUL. */
static char *
t_text_dup (const char * buf, size_t len)
{
  char *              text = malloc (len + 1);

  if (text == NULL)
    hegel_health_fail ("out of memory");
  memcpy (text, buf, len);
  text[len] = '\0';
  return (text);
}

/* Note the input, non-printable bytes escaped. */
static void
t_note_text (hegel_testcase * tc, const char * label, const char * text, size_t len)
{
  char *              line = hegel_alloc (tc, strlen (label) + 4 * len + 64);
  int                 n    = sprintf (line, "%s (%zu bytes): \"", label, len);
  size_t              i;

  for (i = 0; i < len; i ++) {
    unsigned char       c = (unsigned char) text[i];

    if (c >= 0x20 && c < 0x7f && c != '"' && c != '\\')
      line[n ++] = (char) c;
    else
      n += sprintf (line + n, "\\x%02x", (unsigned) c);
  }
  line[n ++] = '"';
  line[n]    = '\0';
  hegel_note (tc, line);
}

/* A drawn order for the first n peer slots (Fisher-Yates): which of two
** addresses gets the lower peer pointer is then up to the engine. */
static void
t_gen_peer_order (hegel_testcase * tc, int n)
{
  int                 i;

  for (i = 0; i + 1 < n; i ++) {
    int                 j   = hegel_draw_int (tc, i, n - 1);
    int                 tmp = shim_peer_slot[i];

    shim_peer_slot[i] = shim_peer_slot[j];
    shim_peer_slot[j] = tmp;
  }
}

#endif /* AFS_ADDR_LIST_COMMON_H */
