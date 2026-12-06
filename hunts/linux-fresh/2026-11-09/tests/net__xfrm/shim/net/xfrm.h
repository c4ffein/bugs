/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <net/xfrm.h>: just the parts net/xfrm/xfrm_replay.c and
** net/xfrm/xfrm_algo.c touch.  The uapi structures (xfrm_replay_state,
** xfrm_replay_state_esn, xfrm_stats, constants) are the kernel's own
** (include/uapi/linux/xfrm.h); xfrm_state / sk_buff / xfrm_offload are our
** layouts with the kernel's field names.  Hooks the tests observe are
** declared here and defined in xfrm_replay_harness.h / xfrm_algo_harness.h. */
#ifndef XSHIM_NET_XFRM_H
#define XSHIM_NET_XFRM_H

#include "../xshim.h"
#include <linux/xfrm.h>
#include <linux/pfkeyv2.h>

/* ---- replay ---- */
enum xfrm_replay_mode {
  XFRM_REPLAY_MODE_LEGACY,
  XFRM_REPLAY_MODE_BMP,
  XFRM_REPLAY_MODE_ESN,
};

#define XFRM_TIME_DEFER       1
#define XFRM_TYPE_REPLAY_PROT 2
#define XFRM_REPLAY_UPDATE    XFRM_AE_CR
#define XFRM_REPLAY_TIMEOUT   XFRM_AE_CE

struct net { int unused; };
struct timer_list { unsigned long expires; int pending; };
struct xfrm_type { u8 flags; };
struct netlink_ext_ack { const char *_msg; };
#define NL_SET_ERR_MSG(extack, msg) do { if (extack) (extack)->_msg = (msg); } while (0)

struct xfrm_state {
  struct net *xs_net;
  struct {
    u32 reqid;
    u8 mode;
    u8 replay_window;
    u8 aalgo, ealgo, calgo;
    u8 flags;
    u16 family;
    u32 extra_flags;
  } props;
  struct xfrm_replay_state replay;
  struct xfrm_replay_state_esn *replay_esn;
  struct xfrm_replay_state preplay;
  struct xfrm_replay_state_esn *preplay_esn;
  enum xfrm_replay_mode repl_mode;
  u32 xflags;
  u32 replay_maxage;
  u32 replay_maxdiff;
  struct timer_list rtimer;
  struct xfrm_stats stats;
  const struct xfrm_type *type;
  u8 dir;
};

static inline struct net *xs_net (struct xfrm_state *x) { return x->xs_net; }

struct km_event {
  union {
    u32 hard;
    u32 proto;
    u32 byid;
    u32 aevent;
    u32 type;
  } data;
  u32 seq;
  u32 portid;
  u32 event;
  struct net *net;
};

struct xfrm_offload {
  struct {
    __u32 low;
    __u32 hi;
  } seq;
  __u32 flags;
  __u32 status;
};

struct skb_shared_info { unsigned short gso_segs; };
struct sk_buff {
  char cb[48] __attribute__ ((aligned (8)));
  struct xfrm_offload *xo;   /* what xfrm_offload(skb) returns */
  bool gso;
  struct skb_shared_info shinfo;
};
#define skb_shinfo(skb) (&(skb)->shinfo)
static inline bool skb_is_gso (const struct sk_buff *skb) { return skb->gso; }
static inline struct xfrm_offload *xfrm_offload (struct sk_buff *skb) { return skb->xo; }

struct xfrm_skb_cb {
  struct { char opaque[8]; } header;
  union {
    struct {
      __u32 low;
      __u32 hi;
    } output;
    struct {
      __be32 low;
      __be32 hi;
    } input;
  } seq;
};
#define XFRM_SKB_CB(__skb) ((struct xfrm_skb_cb *) &((__skb)->cb[0]))

static inline unsigned int xfrm_replay_state_esn_len (struct xfrm_replay_state_esn *replay_esn)
{
  return sizeof (*replay_esn) + replay_esn->bmp_len * sizeof (__u32);
}

extern unsigned long xshim_jiffies;
#define jiffies xshim_jiffies
int  mod_timer (struct timer_list *timer, unsigned long expires);
bool xfrm_aevent_is_on (struct net *net);
void km_state_notify (struct xfrm_state *x, const struct km_event *c);
void xfrm_audit_state_replay_overflow (struct xfrm_state *x, struct sk_buff *skb);
void xfrm_audit_state_replay (struct xfrm_state *x, struct sk_buff *skb, __be32 net_seq);
void xfrm_dev_state_advance_esn (struct xfrm_state *x);

/* ---- algorithms ---- */
struct xfrm_algo_aead_info { char *geniv; u16 icv_truncbits; };
struct xfrm_algo_auth_info { u16 icv_truncbits; u16 icv_fullbits; };
struct xfrm_algo_encr_info { char *geniv; u16 blockbits; u16 defkeybits; };
struct xfrm_algo_comp_info { u16 threshold; };
struct xfrm_algo_desc {
  char *name;
  char *compat;
  u8 available:1;
  u8 pfkey_supported:1;
  union {
    struct xfrm_algo_aead_info aead;
    struct xfrm_algo_auth_info auth;
    struct xfrm_algo_encr_info encr;
    struct xfrm_algo_comp_info comp;
  } uinfo;
  struct sadb_alg desc;
};

int crypto_has_aead (const char *alg_name, u32 type, u32 mask);
int crypto_has_ahash (const char *alg_name, u32 type, u32 mask);
int crypto_has_skcipher (const char *alg_name, u32 type, u32 mask);
int crypto_has_acomp (const char *alg_name, u32 type, u32 mask);

#endif
