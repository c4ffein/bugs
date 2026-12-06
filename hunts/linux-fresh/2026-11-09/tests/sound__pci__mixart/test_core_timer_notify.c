/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* The MSG_SERVICES_TIMER_NOTIFY path of snd_mixart_threaded_irq
** (mixart_core.c): the board reports absolute sample positions of running
** streams; the driver advances each stream's period bookkeeping and calls
** snd_pcm_period_elapsed.
**
** Model (closed form, for positions that never go backwards, starting from a
** freshly started stream at 0):
**   abs_period_elapsed = floor(pos / period_size) * period_size
**   buf_periods        = (pos / period_size) mod periods
**   buf_period_frag    = pos mod period_size
**   snd_pcm_period_elapsed is called once for an entry iff the entry crossed
**   at least one period boundary;
** streams that are not running, or not named, do not change; the pointer the
** driver reports (buf_periods * period_size + frag, snd_mixart_stream_pointer)
** stays inside the buffer; frames come back to the board; no WARN. */
#include "hegel_c.h"
#include "core_sim.h"

#define NSTREAMS 4

struct tstream {
  int card, pcm, capture, sub;
  int running;
  struct sim_stream s;
  u64 pos;                    /* model: last position reported */
};

static struct tstream ts[NSTREAMS];

static void test_timer_notify (hegel_testcase * tc)
{
  int slot[4];
  sim_draw_slots (tc, slot);
  sim_setup (slot, 8);

  int ns = hegel_draw_int (tc, 1, NSTREAMS);
  for (int i = 0; i < ns; i++) {
    struct tstream * t = &ts[i];
    memset (t, 0, sizeof *t);
  again:
    t->card = hegel_draw_int (tc, 0, MIXART_MAX_CARDS - 1);
    t->pcm = hegel_draw_int (tc, 0, MIXART_PCM_TOTAL - 1);
    t->capture = hegel_draw_bool (tc);
    t->sub = t->capture ? 0 : hegel_draw_int (tc, 0, MIXART_PLAYBACK_STREAMS - 1);
    for (int j = 0; j < i; j++)
      if (ts[j].card == t->card && ts[j].pcm == t->pcm && ts[j].capture == t->capture
          && ts[j].sub == t->sub) {
        hegel_assume (tc, 0);
        goto again;
      }
    t->running = hegel_draw_int (tc, 0, 4) != 0;
    t->s.rt.period_size = (snd_pcm_uframes_t) hegel_draw_int (tc, 1, 4096);
    t->s.rt.periods = (unsigned) hegel_draw_int (tc, 2, 128);
    t->s.subs.runtime = &t->s.rt;
    /* start at 0, or at a period boundary just below 2^32 so the position's
    ** high word comes into play (the state is what the driver would have
    ** reached by itself from 0) */
    u64 P0 = t->s.rt.period_size;
    u64 base = 0;
    if (hegel_draw_bool (tc)) base = ((0x100000000ull - hegel_draw_u64 (tc, 0, 4 * P0)) / P0) * P0;
    t->pos = base;
    struct mixart_stream * st = sim_stream_slot (t->card, t->pcm, t->capture, t->sub);
    st->substream = &t->s.subs;
    st->status = t->running ? MIXART_STREAM_STATUS_RUNNING : MIXART_STREAM_STATUS_OPEN;
    st->abs_period_elapsed = base;
    st->buf_periods = (u32) ((base / P0) % t->s.rt.periods);
    st->buf_period_frag = 0;
  }

  int k = 0;
  hegel_collection c = hegel_collection_new (tc, 1, 12);
  while (hegel_collection_more (tc, c)) {
    u32 ids[MIXART_MAX_TIMER_NOTIFY_STREAMS];
    u64 pos[MIXART_MAX_TIMER_NOTIFY_STREAMS];
    int who[MIXART_MAX_TIMER_NOTIFY_STREAMS];
    u32 n = (u32) hegel_draw_int (tc, 0, 6);
    u64 seen_pos[NSTREAMS];
    for (int i = 0; i < ns; i++) seen_pos[i] = ts[i].pos;
    for (u32 e = 0; e < n; e++) {
      int i = hegel_draw_int (tc, 0, ns - 1);
      struct tstream * t = &ts[i];
      u64 step = (u64) t->s.rt.period_size * t->s.rt.periods * 3;
      u64 np = seen_pos[i] + hegel_draw_u64 (tc, 0, step);
      seen_pos[i] = np;
      ids[e] = sim_buffer_id (t->card, t->pcm, t->capture, t->sub);
      pos[e] = np;
      who[e] = i;
    }

    /* expected period_elapsed calls, entry by entry */
    int expect_calls = 0;
    u64 cur[NSTREAMS];
    for (int i = 0; i < ns; i++) cur[i] = ts[i].pos;
    for (u32 e = 0; e < n; e++) {
      struct tstream * t = &ts[who[e]];
      u64 P = t->s.rt.period_size;
      if (t->running && pos[e] / P > cur[who[e]] / P) expect_calls++;
      if (t->running) cur[who[e]] = pos[e];
    }

    char note[120];
    snprintf (note, sizeof note, "notify %d: %u entries", k, n);
    hegel_note (tc, note);

    int calls_before = kshim_period_elapsed;
    int ok = sim_timer_notify (n, ids, pos);
    HEGEL_ASSERT (ok, "board ran out of frames: the driver keeps them");
    HEGEL_ASSERT (kshim_period_elapsed - calls_before == expect_calls,
                  "notify %d: %d period_elapsed calls, model %d", k,
                  kshim_period_elapsed - calls_before, expect_calls);

    for (int i = 0; i < ns; i++) {
      struct tstream * t = &ts[i];
      if (t->running) t->pos = cur[i];
      struct mixart_stream * st = sim_stream_slot (t->card, t->pcm, t->capture, t->sub);
      u64 P = t->s.rt.period_size;
      u64 want_abs = (t->pos / P) * P;
      u32 want_periods = (u32) ((t->pos / P) % t->s.rt.periods);
      u32 want_frag = (u32) (t->pos % P);
      HEGEL_ASSERT (st->abs_period_elapsed == want_abs,
                    "stream %d (P=%llu): abs_period_elapsed %llu, model %llu (pos %llu)", i,
                    (unsigned long long) P, (unsigned long long) st->abs_period_elapsed,
                    (unsigned long long) want_abs, (unsigned long long) t->pos);
      HEGEL_ASSERT (st->buf_periods == want_periods,
                    "stream %d: buf_periods %u, model %u", i, st->buf_periods, want_periods);
      HEGEL_ASSERT (st->buf_period_frag == want_frag,
                    "stream %d: buf_period_frag %u, model %u", i, st->buf_period_frag, want_frag);
      u64 pointer = (u64) st->buf_periods * P + st->buf_period_frag;
      HEGEL_ASSERT (pointer < P * t->s.rt.periods,
                    "stream %d: pointer %llu outside the %llu-frame buffer", i,
                    (unsigned long long) pointer, (unsigned long long) (P * t->s.rt.periods));
    }
    sim_collect_returned ();
    HEGEL_ASSERT (sim.noutstanding == 0, "notify %d: %d command frames not given back",
                  k, sim.noutstanding);
    k++;
  }
  hegel_collection_free (tc, c);
  HEGEL_ASSERT (kshim_warn_count == 0, "WARN fired %d times", kshim_warn_count);
}

int main (void)
{
  hegel_run_test_n (test_timer_notify, 800);
  return 0;
}
