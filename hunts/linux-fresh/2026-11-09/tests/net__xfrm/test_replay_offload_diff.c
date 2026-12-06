/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Differential: the hardware-offload output paths
** (xfrm_replay_overflow_offload / _offload_bmp / _offload_esn, built with
** CONFIG_XFRM_OFFLOAD) against the plain ones they generalise.  An skb
** with an xfrm_offload and gso_segs = N (or a non-GSO skb, N = 1) consumes
** N sequence numbers, so:
**   - on success, the final counters equal N successive plain calls on a
**     copy of the state, and the first sequence number the skb (and xo)
**     carries equals the first plain call's;
**   - on -EOVERFLOW the counters are exactly as before the call (the plain
**     paths restore them; a call that fails must not consume or rewind
**     anything).
** Suspected red (from reading): _offload_esn, on 64-bit exhaustion,
** decrements replay_esn->oseq although it never stored the advanced value
** (it advanced only its local copy), so a failed call rewinds oseq by one
** and the next packet reuses a sequence number. */
#define CONFIG_XFRM_OFFLOAD 1
#include "xfrm_replay_harness.h"

static u64 oseq_of (const struct xfrm_state *x)
{
  if (x->repl_mode == XFRM_REPLAY_MODE_LEGACY)
    return x->replay.oseq;
  if (x->repl_mode == XFRM_REPLAY_MODE_BMP)
    return x->replay_esn->oseq;
  return ((u64) x->replay_esn->oseq_hi << 32) | x->replay_esn->oseq;
}

static void set_oseq (struct xfrm_state *x, u64 v)
{
  if (x->repl_mode == XFRM_REPLAY_MODE_LEGACY) {
    x->replay.oseq = (u32) v;
  } else {
    x->replay_esn->oseq = (u32) v;
    x->replay_esn->oseq_hi = (u32) (v >> 32);
  }
}

static int plain_overflow (struct xfrm_state *x, struct sk_buff *skb)
{
  switch (x->repl_mode) {
  case XFRM_REPLAY_MODE_BMP: return xfrm_replay_overflow_bmp (x, skb);
  case XFRM_REPLAY_MODE_ESN: return xfrm_replay_overflow_esn (x, skb);
  default: return __xfrm_replay_overflow (x, skb);
  }
}

static void test_offload (hegel_testcase *tc)
{
  enum xfrm_replay_mode mode = (enum xfrm_replay_mode) hegel_draw_int (tc, 0, 2);
  struct xfrm_state *x = xr_new_state (tc, mode, 1, 32);
  struct xfrm_state *y = xr_new_state (tc, mode, 1, 32);
  bool esn = mode == XFRM_REPLAY_MODE_ESN;
  bool may_wrap = !esn && hegel_draw_bool (tc);
  if (may_wrap) {
    x->props.extra_flags |= XFRM_SA_XFLAG_OSEQ_MAY_WRAP;
    y->props.extra_flags |= XFRM_SA_XFLAG_OSEQ_MAY_WRAP;
  }
  g_aevent_on = false;

  u64 max = esn ? UINT64_MAX : 0xFFFFFFFFULL;
  u64 start;
  int where = hegel_draw_int (tc, 0, 3);
  if (where == 0)
    start = max - hegel_draw_u64 (tc, 0, 70);
  else if (where == 1 && esn)
    start = (hegel_draw_u64 (tc, 0, 4) << 32) | (0xFFFFFFFFULL - hegel_draw_u64 (tc, 0, 70));
  else
    start = hegel_draw_u64 (tc, 0, max);
  set_oseq (x, start);
  set_oseq (y, start);

  bool gso = hegel_draw_bool (tc);
  unsigned int segs = gso ? (unsigned int) hegel_draw_int (tc, 1, 64) : 1;

  struct sk_buff *skb = xr_new_skb (tc);
  struct xfrm_offload *xo = hegel_alloc (tc, sizeof *xo);
  skb->xo = xo;
  skb->gso = gso;
  skb->shinfo.gso_segs = (unsigned short) segs;

  char note[160];
  snprintf (note, sizeof note, "mode %d start %llu (hi %u lo %u) %s segs %u may_wrap %d", mode,
            (unsigned long long) start, (u32) (start >> 32), (u32) start, gso ? "gso" : "non-gso",
            segs, may_wrap);
  hegel_note (tc, note);

  int r = xfrm_replay_overflow (x, skb);
  u64 first = ((u64) XFRM_SKB_CB (skb)->seq.output.hi << 32) | XFRM_SKB_CB (skb)->seq.output.low;
  u64 xo_first = ((u64) xo->seq.hi << 32) | xo->seq.low;

  if (r != 0) {
    HEGEL_ASSERT (r == -EOVERFLOW, "offload overflow returned %d", r);
    HEGEL_ASSERT (oseq_of (x) == start, "failed offload call moved oseq %llu -> %llu "
                  "(hi %u lo %u -> hi %u lo %u)", (unsigned long long) start,
                  (unsigned long long) oseq_of (x), (u32) (start >> 32), (u32) start,
                  (u32) (oseq_of (x) >> 32), (u32) oseq_of (x));
    /* the plain path must also run out within those segs */
    bool plain_failed = false;
    struct sk_buff *pskb = xr_new_skb (tc);
    for (unsigned int i = 0; i < segs && !plain_failed; i++) {
      memset (pskb, 0, sizeof *pskb);
      plain_failed = plain_overflow (y, pskb) != 0;
    }
    HEGEL_ASSERT (plain_failed, "offload refused %u segs from %llu, plain path hands them out",
                  segs, (unsigned long long) start);
    return;
  }

  struct sk_buff *pskb = xr_new_skb (tc);
  u64 plain_first = 0;
  for (unsigned int i = 0; i < segs; i++) {
    memset (pskb, 0, sizeof *pskb);
    int pr = plain_overflow (y, pskb);
    HEGEL_ASSERT (pr == 0, "offload accepted %u segs from %llu, plain path failed at seg %u",
                  segs, (unsigned long long) start, i);
    if (i == 0)
      plain_first = ((u64) XFRM_SKB_CB (pskb)->seq.output.hi << 32)
                    | XFRM_SKB_CB (pskb)->seq.output.low;
  }
  HEGEL_ASSERT (oseq_of (x) == oseq_of (y), "after %u segs: offload oseq %llu, plain %llu",
                segs, (unsigned long long) oseq_of (x), (unsigned long long) oseq_of (y));
  HEGEL_ASSERT (first == plain_first, "first seq of the skb: offload %llu, plain %llu",
                (unsigned long long) first, (unsigned long long) plain_first);
  HEGEL_ASSERT (xo_first == plain_first, "first seq in xo: %llu, plain %llu",
                (unsigned long long) xo_first, (unsigned long long) plain_first);
}

int main (void)
{
  hegel_run_test_n (test_offload, 2000);
  return 0;
}
