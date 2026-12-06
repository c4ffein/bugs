/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* net/xfrm/xfrm_replay.c, included by path, plus the hooks it calls and
** helpers to build an xfrm_state in each replay mode.  Define
** CONFIG_XFRM_OFFLOAD before including this to get the offload output
** paths (xfrm_replay_overflow_offload*) as well as the plain ones. */
#ifndef XFRM_REPLAY_HARNESS_H
#define XFRM_REPLAY_HARNESS_H

#include "hegel_c.h"
#include <net/xfrm.h>

#include "net/xfrm/xfrm_replay.c"

unsigned long xshim_jiffies = 1000;
static bool g_aevent_on;
static int g_notifies, g_audit_overflow, g_audit_replay, g_dev_advance;

void xshim_bug (const char *cond, const char *file, int line)
{
  static char msg[256];
  snprintf (msg, sizeof msg, "kernel BUG/WARN(%s) at %s:%d", cond, file, line);
  hegel_fail_with_origin ("kernel BUG/WARN", msg);
}

int mod_timer (struct timer_list *timer, unsigned long expires)
{
  int was = timer->pending;
  timer->pending = 1;
  timer->expires = expires;
  return was;
}

bool xfrm_aevent_is_on (struct net *net) { (void) net; return g_aevent_on; }
void km_state_notify (struct xfrm_state *x, const struct km_event *c)
{
  (void) x; (void) c;
  g_notifies++;
}
void xfrm_audit_state_replay_overflow (struct xfrm_state *x, struct sk_buff *skb)
{
  (void) x; (void) skb;
  g_audit_overflow++;
}
void xfrm_audit_state_replay (struct xfrm_state *x, struct sk_buff *skb, __be32 net_seq)
{
  (void) x; (void) skb; (void) net_seq;
  g_audit_replay++;
}
void xfrm_dev_state_advance_esn (struct xfrm_state *x) { (void) x; g_dev_advance++; }

static struct net g_net;
static const struct xfrm_type g_type_replay = { .flags = XFRM_TYPE_REPLAY_PROT };

/* A state in the given mode.  For BMP/ESN, bmp_len words of bitmap
** (zeroed: nothing received inside the window yet), window w, input
** direction; x->repl_mode is set by the kernel's own xfrm_init_replay. */
static struct xfrm_state *xr_new_state (hegel_testcase *tc, enum xfrm_replay_mode mode,
                                        unsigned int bmp_len, u32 w)
{
  struct xfrm_state *x = hegel_alloc (tc, sizeof *x);
  x->xs_net = &g_net;
  x->type = &g_type_replay;
  x->dir = XFRM_SA_DIR_IN;
  if (mode == XFRM_REPLAY_MODE_LEGACY) {
    x->props.replay_window = (u8) w;
  } else {
    size_t len = sizeof (struct xfrm_replay_state_esn) + bmp_len * sizeof (__u32);
    x->replay_esn = hegel_alloc (tc, len);
    x->preplay_esn = hegel_alloc (tc, len);
    x->replay_esn->bmp_len = bmp_len;
    x->preplay_esn->bmp_len = bmp_len;
    x->replay_esn->replay_window = w;
    x->preplay_esn->replay_window = w;
    if (mode == XFRM_REPLAY_MODE_ESN)
      x->props.flags |= XFRM_STATE_ESN;
  }
  struct netlink_ext_ack ack = { 0 };
  int r = xfrm_init_replay (x, &ack);
  if (r != 0 || x->repl_mode != mode) {
    char msg[160];
    snprintf (msg, sizeof msg, "xfrm_init_replay(mode %d, bmp_len %u, w %u) = %d (%s), mode %d",
              mode, bmp_len, w, r, ack._msg ? ack._msg : "", x->repl_mode);
    hegel_health_fail (msg);
  }
  return x;
}

static struct sk_buff *xr_new_skb (hegel_testcase *tc)
{
  return hegel_alloc (tc, sizeof (struct sk_buff));
}

/* Receive one packet carrying sequence number `full` (64-bit; only its low
** half is on the wire) as the ESP input path does:
**   xfrm_replay_check -> [ESN: high half inferred with xfrm_replay_seqhi
**   and authenticated; a wrong guess fails the ICV] -> xfrm_replay_recheck
**   -> xfrm_replay_advance.
** Returns true when the packet was accepted (and advanced). */
static bool xr_receive (struct xfrm_state *x, struct sk_buff *skb, u64 full)
{
  __be32 net_seq = htonl ((u32) full);
  memset (skb, 0, sizeof *skb);
  if (xfrm_replay_check (x, skb, net_seq) != 0)
    return false;
  if (x->repl_mode == XFRM_REPLAY_MODE_ESN) {
    u32 hi = xfrm_replay_seqhi (x, net_seq);
    XFRM_SKB_CB (skb)->seq.input.hi = htonl (hi);
    if (hi != (u32) (full >> 32))
      return false;  /* authentication fails with the wrong high half */
  }
  if (xfrm_replay_recheck (x, skb, net_seq) != 0)
    return false;
  xfrm_replay_advance (x, net_seq);
  return true;
}

/* The receiver's top sequence number as a 64-bit value. */
static u64 xr_top (const struct xfrm_state *x)
{
  if (x->repl_mode == XFRM_REPLAY_MODE_LEGACY)
    return x->replay.seq;
  if (x->repl_mode == XFRM_REPLAY_MODE_BMP)
    return x->replay_esn->seq;
  return ((u64) x->replay_esn->seq_hi << 32) | x->replay_esn->seq;
}

static u32 xr_window (const struct xfrm_state *x)
{
  return x->repl_mode == XFRM_REPLAY_MODE_LEGACY ? x->props.replay_window
                                                 : x->replay_esn->replay_window;
}

/* Model of an anti-replay receiver (RFC 4303 section 3.4.3): the set of
** sequence numbers accepted so far (64-bit) and the highest one. */
#define XR_MAX_SEEN 256
struct xr_model {
  u64 top;
  u32 w;
  int n_seen;
  u64 seen[XR_MAX_SEEN];
};

static bool xr_model_seen (const struct xr_model *m, u64 s)
{
  for (int i = 0; i < m->n_seen; i++)
    if (m->seen[i] == s)
      return true;
  return false;
}

/* Must a correct receiver accept s?  New (above top), or inside the
** window [top - w + 1, top] and not yet accepted. */
static bool xr_model_accepts (const struct xr_model *m, u64 s)
{
  if (s == 0)
    return false;
  if (s > m->top)
    return true;
  if (m->top - s >= m->w)
    return false;
  return !xr_model_seen (m, s);
}

static void xr_model_accept (struct xr_model *m, u64 s)
{
  if (m->n_seen < XR_MAX_SEEN)
    m->seen[m->n_seen++] = s;
  if (s > m->top)
    m->top = s;
}

/* One property run, shared by the three receiver modes: a drawn traffic
** pattern of genuine packets (fresh ones ahead of the window, late ones
** inside or just below it, exact duplicates of accepted ones) must be
** accepted exactly when the model accepts it, and the state's top must
** track the model's. */
static void xr_receiver_property (hegel_testcase *tc, enum xfrm_replay_mode mode)
{
  unsigned int bmp_len = 0;
  u32 w;
  if (mode == XFRM_REPLAY_MODE_LEGACY) {
    w = (u32) hegel_draw_int (tc, 1, 32);
  } else {
    bmp_len = (unsigned int) hegel_draw_int (tc, 1, 8);
    w = (u32) hegel_draw_int (tc, 1, (int) bmp_len * 32);
  }
  struct xfrm_state *x = xr_new_state (tc, mode, bmp_len, w);
  struct sk_buff *skb = xr_new_skb (tc);

  /* starting point: a fresh SA, or a state set from userspace (NEWAE)
  ** with nothing received inside the window, near a 2^32 boundary */
  u64 top0 = 0;
  int start = hegel_draw_int (tc, 0, 2);
  if (start == 1) {
    u64 hi = mode == XFRM_REPLAY_MODE_ESN ? hegel_draw_u64 (tc, 0, 3) : 0;
    u64 below = hegel_draw_u64 (tc, 0, 3ULL * w + 3);
    top0 = (hi << 32) + 0xFFFFFFFFULL - below;
  } else if (start == 2) {
    top0 = hegel_draw_u64 (tc, 1, mode == XFRM_REPLAY_MODE_ESN ? 0xFFFFFFF0FFFFFFFFULL
                                                               : 0xFFFF0000ULL);
  }
  if (mode == XFRM_REPLAY_MODE_LEGACY) {
    x->replay.seq = (u32) top0;
  } else {
    x->replay_esn->seq = (u32) top0;
    x->replay_esn->seq_hi = (u32) (top0 >> 32);
    memcpy (x->preplay_esn, x->replay_esn, xfrm_replay_state_esn_len (x->replay_esn));
  }

  /* async-event notification on or off: exercises xfrm_replay_notify*
  ** (its memcmp/memcpy over the ESN state) without changing verdicts */
  g_aevent_on = hegel_draw_bool (tc);
  x->replay_maxdiff = (u32) hegel_draw_int (tc, 0, 8);
  x->replay_maxage = (u32) hegel_draw_int (tc, 0, 1);

  struct xr_model *m = hegel_alloc (tc, sizeof *m);
  m->top = top0;
  m->w = w;

  char note[200];
  snprintf (note, sizeof note, "mode %d, window %u, bmp_len %u, start top %llu (hi %u lo %u)",
            mode, w, bmp_len, (unsigned long long) top0, (u32) (top0 >> 32), (u32) top0);
  hegel_note (tc, note);

  u64 limit = mode == XFRM_REPLAY_MODE_ESN ? 0xFFFFFFFFFFFF0000ULL : 0xFFFFFFFFULL;
  int steps = hegel_draw_int (tc, 1, 40);
  for (int i = 0; i < steps; i++) {
    int kind = hegel_draw_int (tc, 0, 2);
    u64 s;
    if (kind == 0 || (kind == 2 && m->n_seen == 0)) {
      u64 ahead = hegel_draw_u64 (tc, 1, 2ULL * w + 3);
      if (m->top + ahead > limit)
        continue;
      s = m->top + ahead;
    } else if (kind == 1) {
      u64 back = hegel_draw_u64 (tc, 0, (u64) w + 2);
      if (back >= m->top)
        continue;
      s = m->top - back;
    } else {
      s = m->seen[hegel_draw_int (tc, 0, m->n_seen - 1)];
    }
    bool want = xr_model_accepts (m, s);
    bool dup = xr_model_seen (m, s);
    snprintf (note, sizeof note, "packet %d: seq %llu (hi %u lo %u), top %llu: model %s",
              i, (unsigned long long) s, (u32) (s >> 32), (u32) s,
              (unsigned long long) m->top, want ? "accept" : "drop");
    hegel_note (tc, note);
    bool got = xr_receive (x, skb, s);
    HEGEL_ASSERT (!(got && dup), "replayed packet seq %llu accepted (window %u, mode %d)",
                  (unsigned long long) s, w, mode);
    HEGEL_ASSERT (got == want, "seq %llu: kernel %s, model %s (window %u, mode %d, top %llu)",
                  (unsigned long long) s, got ? "accepted" : "dropped",
                  want ? "accepts" : "drops", w, mode, (unsigned long long) m->top);
    if (got)
      xr_model_accept (m, s);
    HEGEL_ASSERT (xr_top (x) == m->top, "top %llu after seq %llu, model top %llu",
                  (unsigned long long) xr_top (x), (unsigned long long) s,
                  (unsigned long long) m->top);
  }
}

#endif
