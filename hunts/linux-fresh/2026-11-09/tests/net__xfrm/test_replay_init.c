/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* xfrm_init_replay contract, from its code and kernel-doc-free comments:
**   - no replay_esn -> LEGACY, returns 0;
**   - replay_esn with replay_window > bmp_len * 32 -> -EINVAL with an
**     extack message, mode untouched;
**   - ESN flag, window 0, direction unset or IN -> -EINVAL;
**   - otherwise ESN mode with the flag, BMP without; returns 0.
** And for every state it accepts, the receiver functions never index the
** bitmap beyond bmp_len words (ASan: the bitmap is allocated at exactly
** xfrm_replay_state_esn_len bytes) over a short drawn packet sequence. */
#include "xfrm_replay_harness.h"

static void test_init (hegel_testcase *tc)
{
  struct xfrm_state *x = hegel_alloc (tc, sizeof *x);
  x->xs_net = &g_net;
  x->type = &g_type_replay;
  x->dir = (u8) hegel_draw_int (tc, 0, 2);
  bool has_esn = hegel_draw_int (tc, 0, 3) != 0;
  bool esn_flag = hegel_draw_bool (tc);
  if (esn_flag)
    x->props.flags |= XFRM_STATE_ESN;
  unsigned int bmp_len = (unsigned int) hegel_draw_int (tc, 0, 8);
  u32 w = (u32) hegel_draw_int (tc, 0, 300);

  if (has_esn) {
    size_t len = sizeof (struct xfrm_replay_state_esn) + bmp_len * sizeof (__u32);
    /* malloc, not hegel_alloc: exact size, so ASan sees one word past */
    x->replay_esn = malloc (len);
    x->preplay_esn = malloc (len);
    memset (x->replay_esn, 0, len);
    x->replay_esn->bmp_len = bmp_len;
    x->replay_esn->replay_window = w;
    memcpy (x->preplay_esn, x->replay_esn, len);
  } else {
    x->props.replay_window = (u8) (w > 32 ? 32 : w);
  }
  x->repl_mode = (enum xfrm_replay_mode) 7;  /* poison: must be set on success */

  struct netlink_ext_ack ack = { 0 };
  int r = xfrm_init_replay (x, &ack);
  char note[128];
  snprintf (note, sizeof note, "esn %d flag %d dir %u bmp_len %u w %u -> %d", has_esn, esn_flag,
            x->dir, bmp_len, w, r);
  hegel_note (tc, note);

  if (!has_esn) {
    HEGEL_ASSERT (r == 0 && x->repl_mode == XFRM_REPLAY_MODE_LEGACY, "legacy init: r=%d mode %d",
                  r, x->repl_mode);
  } else if (w > bmp_len * 32) {
    HEGEL_ASSERT (r == -EINVAL && ack._msg, "window %u > %u bits accepted (r=%d)", w,
                  bmp_len * 32, r);
  } else if (esn_flag && w == 0 && (x->dir == 0 || x->dir == XFRM_SA_DIR_IN)) {
    HEGEL_ASSERT (r == -EINVAL && ack._msg, "ESN input window 0 accepted (r=%d)", r);
  } else {
    HEGEL_ASSERT (r == 0, "valid replay state refused: %d (%s)", r, ack._msg ? ack._msg : "");
    HEGEL_ASSERT (x->repl_mode == (esn_flag ? XFRM_REPLAY_MODE_ESN : XFRM_REPLAY_MODE_BMP),
                  "mode %d for esn flag %d", x->repl_mode, esn_flag);
  }

  if (r == 0) {
    struct sk_buff *skb = xr_new_skb (tc);
    int n = hegel_draw_int (tc, 0, 10);
    for (int i = 0; i < n; i++) {
      u32 seq = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFULL);
      memset (skb, 0, sizeof *skb);
      if (xfrm_replay_check (x, skb, htonl (seq)) == 0) {
        if (x->repl_mode == XFRM_REPLAY_MODE_ESN)
          XFRM_SKB_CB (skb)->seq.input.hi = htonl (xfrm_replay_seqhi (x, htonl (seq)));
        if (xfrm_replay_recheck (x, skb, htonl (seq)) == 0)
          xfrm_replay_advance (x, htonl (seq));
      }
    }
  }
  free (x->replay_esn);
  free (x->preplay_esn);
}

int main (void)
{
  hegel_run_test_n (test_init, 2000);
  return 0;
}
