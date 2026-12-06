/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Output sequence numbers (xfrm_replay_overflow, non-offload build:
** __xfrm_replay_overflow / xfrm_replay_overflow_bmp / _esn), against a
** model sender, from a drawn start near the 2^32 / 2^64 limits:
**   - each successful call hands out the next sequence number (64-bit for
**     ESN, 32-bit otherwise, wrapping to 0 only with
**     XFRM_SA_XFLAG_OSEQ_MAY_WRAP in non-ESN modes), so no number is ever
**     handed out twice;
**   - when the space is exhausted the call returns -EOVERFLOW, audits,
**     and leaves the counters exactly as they were (so every later call
**     fails the same way);
**   - a type without XFRM_TYPE_REPLAY_PROT never touches the counters. */
#include "xfrm_replay_harness.h"

static const struct xfrm_type g_type_noprot = { .flags = 0 };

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

static void test_output (hegel_testcase *tc)
{
  enum xfrm_replay_mode mode = (enum xfrm_replay_mode) hegel_draw_int (tc, 0, 2);
  struct xfrm_state *x = xr_new_state (tc, mode, 1, mode == XFRM_REPLAY_MODE_LEGACY ? 32 : 32);
  struct sk_buff *skb = xr_new_skb (tc);
  bool esn = mode == XFRM_REPLAY_MODE_ESN;
  bool may_wrap = !esn && hegel_draw_bool (tc);
  if (may_wrap)
    x->props.extra_flags |= XFRM_SA_XFLAG_OSEQ_MAY_WRAP;
  bool prot = hegel_draw_int (tc, 0, 7) != 0;
  if (!prot)
    x->type = &g_type_noprot;
  g_aevent_on = hegel_draw_bool (tc);

  u64 max = esn ? UINT64_MAX : 0xFFFFFFFFULL;
  u64 start = max - hegel_draw_u64 (tc, 0, 6);
  if (hegel_draw_int (tc, 0, 3) == 0)
    start = hegel_draw_u64 (tc, 0, max);
  set_oseq (x, start);

  char note[160];
  snprintf (note, sizeof note, "mode %d, start oseq %llu, may_wrap %d, replay_prot %d",
            mode, (unsigned long long) start, may_wrap, prot);
  hegel_note (tc, note);

  u64 cur = start;
  int n = hegel_draw_int (tc, 1, 12);
  for (int i = 0; i < n; i++) {
    memset (skb, 0, sizeof *skb);
    int audits = g_audit_overflow;
    int r = xfrm_replay_overflow (x, skb);
    if (!prot) {
      HEGEL_ASSERT (r == 0 && oseq_of (x) == cur, "no replay protection, but oseq moved / r=%d", r);
      continue;
    }
    bool exhausted = cur == max && !(may_wrap);
    if (exhausted) {
      HEGEL_ASSERT (r == -EOVERFLOW, "call %d: oseq %llu exhausted, overflow returned %d",
                    i, (unsigned long long) cur, r);
      HEGEL_ASSERT (oseq_of (x) == cur, "call %d: failed overflow moved oseq %llu -> %llu",
                    i, (unsigned long long) cur, (unsigned long long) oseq_of (x));
      HEGEL_ASSERT (g_audit_overflow == audits + 1, "overflow not audited");
      continue;
    }
    u64 next = cur == max ? 0 : cur + 1;
    HEGEL_ASSERT (r == 0, "call %d: oseq %llu, overflow returned %d", i,
                  (unsigned long long) cur, r);
    HEGEL_ASSERT (oseq_of (x) == next, "call %d: oseq %llu -> %llu, expected %llu", i,
                  (unsigned long long) cur, (unsigned long long) oseq_of (x),
                  (unsigned long long) next);
    u64 handed = ((u64) XFRM_SKB_CB (skb)->seq.output.hi << 32) | XFRM_SKB_CB (skb)->seq.output.low;
    HEGEL_ASSERT (handed == next, "call %d: packet got seq %llu, expected %llu", i,
                  (unsigned long long) handed, (unsigned long long) next);
    cur = next;
  }
}

int main (void)
{
  hegel_run_test_n (test_output, 2000);
  return 0;
}
