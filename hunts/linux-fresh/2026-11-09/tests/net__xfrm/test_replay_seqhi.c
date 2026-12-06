/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* xfrm_replay_seqhi (RFC 4303 Appendix A2.2): for an ESN receiver with
** 64-bit top T and window w, the high half inferred from the low 32 bits
** of a sequence number s is s's own high half whenever s lies in the
** range the algorithm covers, [T - w + 1, T - w + 2^32] (and s >= 1).
** Without XFRM_STATE_ESN it returns 0. */
#include "xfrm_replay_harness.h"

static void test_seqhi (hegel_testcase *tc)
{
  unsigned int bmp_len = (unsigned int) hegel_draw_int (tc, 1, 8);
  u32 w = (u32) hegel_draw_int (tc, 1, (int) bmp_len * 32);
  struct xfrm_state *x = xr_new_state (tc, XFRM_REPLAY_MODE_ESN, bmp_len, w);

  u64 top;
  if (hegel_draw_bool (tc)) {
    u64 hi = hegel_draw_u64 (tc, 0, 0xFFFFFFFEULL);
    u64 lo = hegel_draw_bool (tc) ? hegel_draw_u64 (tc, 0, 3ULL * w)
                                  : 0xFFFFFFFFULL - hegel_draw_u64 (tc, 0, 3ULL * w);
    top = (hi << 32) | lo;
  } else {
    top = hegel_draw_u64 (tc, 0, 0xFFFFFFFEFFFFFFFFULL);
  }
  x->replay_esn->seq = (u32) top;
  x->replay_esn->seq_hi = (u32) (top >> 32);

  /* s = T - w + 1 + off, off in [0, 2^32 - 1] */
  u64 off;
  int where = hegel_draw_int (tc, 0, 2);
  if (where == 0)
    off = hegel_draw_u64 (tc, 0, 3ULL * w);
  else if (where == 1)
    off = 0xFFFFFFFFULL - hegel_draw_u64 (tc, 0, 3ULL * w);
  else
    off = hegel_draw_u64 (tc, 0, 0xFFFFFFFFULL);
  u64 base = top - w + 1;            /* may wrap below 0 for small T */
  if (top + 1 < w)
    hegel_assume (tc, off >= (u64) w - 1 - top + 1);  /* keep s >= 1 */
  u64 s = base + off;

  char note[160];
  snprintf (note, sizeof note, "w %u top %llu s %llu (hi %u lo %u)", w,
            (unsigned long long) top, (unsigned long long) s, (u32) (s >> 32), (u32) s);
  hegel_note (tc, note);
  u32 hi = xfrm_replay_seqhi (x, htonl ((u32) s));
  HEGEL_ASSERT (hi == (u32) (s >> 32), "seqhi(lo %u) = %u, true high half %u (top %llu, w %u)",
                (u32) s, hi, (u32) (s >> 32), (unsigned long long) top, w);

  x->props.flags &= (u8) ~XFRM_STATE_ESN;
  HEGEL_ASSERT (xfrm_replay_seqhi (x, htonl ((u32) s)) == 0, "seqhi without ESN is not 0");
}

int main (void)
{
  hegel_run_test_n (test_seqhi, 2000);
  return 0;
}
