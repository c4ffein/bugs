/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Robustness of the MSG_SERVICES_TIMER_NOTIFY path of snd_mixart_threaded_irq
** (mixart_core.c) against any buffer_id and any stream_count the board may
** send.
**
** The handler decodes card / pcm / substream numbers from buffer_id and
** checks them against num_cards, MIXART_PCM_TOTAL and
** MIXART_PLAYBACK_STREAMS, and checks stream_count against the notify
** array.  Properties:
**   - no undefined behaviour or out-of-bounds access (UBSan with
**     -fno-sanitize-recover, ASan): the card number is a 4-bit field (0..15)
**     while mgr->chip[] has MIXART_MAX_CARDS (4) entries;
**   - entries whose ids are out of range change no stream;
**   - the stream_count check WARNs (snd_BUG_ON) only when stream_count is
**     above MIXART_MAX_TIMER_NOTIFY_STREAMS, and then no stream changes.
** Positions are kept small so the period loop stays short. */
#include "hegel_c.h"
#include "core_sim.h"

static struct sim_stream S[MIXART_MAX_CARDS][MIXART_PCM_TOTAL][MIXART_PLAYBACK_STREAMS + 1];

static int id_valid (u32 id)
{
  u32 card = (id & MIXART_NOTIFY_CARD_MASK) >> MIXART_NOTIFY_CARD_OFFSET;
  u32 pcm = (id & MIXART_NOTIFY_PCM_MASK) >> MIXART_NOTIFY_PCM_OFFSET;
  u32 sub = id & MIXART_NOTIFY_SUBS_MASK;
  return card < MIXART_MAX_CARDS && pcm < MIXART_PCM_TOTAL && sub < MIXART_PLAYBACK_STREAMS;
}

static void test_notify_bad_ids (hegel_testcase * tc)
{
  int slot[4] = { 0, 0, 0, 0 };
  sim_setup (slot, 4);
  kshim_warn_fatal = 0;

  /* every stream of every card running, period 64 frames, 4 periods */
  for (int c = 0; c < MIXART_MAX_CARDS; c++)
    for (int p = 0; p < MIXART_PCM_TOTAL; p++)
      for (int s = 0; s <= MIXART_PLAYBACK_STREAMS; s++) {
        int capture = s == MIXART_PLAYBACK_STREAMS;
        struct sim_stream * x = &S[c][p][s];
        memset (x, 0, sizeof *x);
        x->rt.period_size = 64;
        x->rt.periods = 4;
        x->subs.runtime = &x->rt;
        struct mixart_stream * st = sim_stream_slot (c, p, capture, capture ? 0 : s);
        st->substream = &x->subs;
        st->status = MIXART_STREAM_STATUS_RUNNING;
      }

  u32 count_field;
  u32 n;
  if (hegel_draw_int (tc, 0, 4) == 0) {
    count_field = (u32) hegel_draw_u64 (tc, MIXART_MAX_TIMER_NOTIFY_STREAMS + 1, 0xffffffffu);
    n = MIXART_MAX_TIMER_NOTIFY_STREAMS;
  } else {
    n = (u32) hegel_draw_int (tc, 0, 8);
    count_field = n;
  }
  u32 ids[MIXART_MAX_TIMER_NOTIFY_STREAMS];
  u64 pos[MIXART_MAX_TIMER_NOTIFY_STREAMS];
  for (u32 e = 0; e < n; e++) {
    if (hegel_draw_bool (tc)) ids[e] = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
    else                      ids[e] = (u32) hegel_draw_int (tc, 0, 0xffff);
    pos[e] = hegel_draw_u64 (tc, 0, 1024);
  }

  char note[200];
  snprintf (note, sizeof note, "stream_count field %u, %u entries, first id %#x", count_field, n,
            n ? ids[0] : 0);
  hegel_note (tc, note);

  /* the payload with the raw stream_count field */
  u32 w[1 + 4 * MIXART_MAX_TIMER_NOTIFY_STREAMS];
  u32 nw = 1;
  w[0] = count_field;
  for (u32 e = 0; e < n; e++) {
    w[nw++] = ids[e];
    w[nw++] = 1;
    w[nw++] = (u32) (pos[e] >> 32);
    w[nw++] = (u32) pos[e];
  }
  u8 payload[MSG_DEFAULT_SIZE];
  sim_words_to_payload (w, nw, payload);
  int sent = sim_send_command (MSG_SERVICES_TIMER_NOTIFY, payload, 4 * nw);
  HEGEL_ASSERT (sent, "board ran out of frames");

  int too_many = count_field > MIXART_MAX_TIMER_NOTIFY_STREAMS;
  HEGEL_ASSERT (too_many == (kshim_warn_count > 0),
                "stream_count %u: %d WARNs", count_field, kshim_warn_count);

  /* which streams may have moved: entries up to the first bad one (the
  ** handler stops at it) */
  int may_move[MIXART_MAX_CARDS][MIXART_PCM_TOTAL][MIXART_PLAYBACK_STREAMS + 1];
  memset (may_move, 0, sizeof may_move);
  if (!too_many)
    for (u32 e = 0; e < n && id_valid (ids[e]); e++) {
      u32 c = (ids[e] & MIXART_NOTIFY_CARD_MASK) >> MIXART_NOTIFY_CARD_OFFSET;
      u32 p = (ids[e] & MIXART_NOTIFY_PCM_MASK) >> MIXART_NOTIFY_PCM_OFFSET;
      u32 s = ids[e] & MIXART_NOTIFY_SUBS_MASK;
      if (ids[e] & MIXART_NOTIFY_CAPT_MASK) may_move[c][p][MIXART_PLAYBACK_STREAMS] = 1;
      else                                  may_move[c][p][s] = 1;
    }
  for (int c = 0; c < MIXART_MAX_CARDS; c++)
    for (int p = 0; p < MIXART_PCM_TOTAL; p++)
      for (int s = 0; s <= MIXART_PLAYBACK_STREAMS; s++) {
        int capture = s == MIXART_PLAYBACK_STREAMS;
        struct mixart_stream * st = sim_stream_slot (c, p, capture, capture ? 0 : s);
        if (!may_move[c][p][s])
          HEGEL_ASSERT (st->abs_period_elapsed == 0 && st->buf_periods == 0
                        && st->buf_period_frag == 0,
                        "stream card %d pcm %d %s %d changed though no valid entry named it",
                        c, p, capture ? "capture" : "playback", capture ? 0 : s);
      }
}

int main (void)
{
  hegel_run_test_n (test_notify_bad_ids, 1000);
  return 0;
}
