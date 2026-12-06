/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Counting across stop/start (drivers/perf/amlogic), against the struct pmu
** contract in include/linux/perf_event.h:
**   "->stop() with PERF_EF_UPDATE will read the counter and update
**    period/count values like ->read() would."
**   "->start() with PERF_EF_RELOAD will reprogram the counter value, must be
**    preceded by a ->stop() with PERF_EF_UPDATE."
**   "->del() must always PERF_EF_UPDATE stop an event. If it calls ->stop()
**    that must deal with already being stopped without PERF_EF_UPDATE."
** i.e. event->count is cumulative over every running interval, and a del()
** after a stop() must not lose what the stop() recorded.  This driver
** stores an absolute value (local64_set of counters + registers) and
** start() zeroes pmu->counters while stop() disables (and so zeroes) the
** hardware, so a restarted event starts again from 0, and stop(UPDATE)
** followed by del() recomputes the count without the registers' share.
** Property: after every read / stop(UPDATE) / del, event->count equals the
** traffic seen while the event was running. */
#include "h24_ddr.h"

static void test_count_restart (hegel_testcase *tc)
{
  const struct dmc_hw_info *hw = h_socs[hegel_draw_int (tc, 0, 2)];
  u64 config = (u64) hegel_draw_int (tc, 0, hw->chann_nr);
  int nops = hegel_draw_int (tc, 0, 30), op, c, running = 1;
  u64 model = 0;
  struct perf_event ev;
  char note[96];

  HEGEL_ASSERT (h_create (hw) == 0, "probe failed");
  HEGEL_ASSERT (h_event_init (&ev, config, 0x1, 0) == 0, "event_init rejected");
  h_pmu ()->pmu.add (&ev, PERF_EF_START);

  for (op = 0; op < nops; op++) {
    int kind = hegel_draw_int (tc, 0, 4);
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    switch (kind) {
    case 0: { /* traffic */
      u32 all = (u32) hegel_draw_int (tc, 0, 50000);
      u32 ch[4];
      for (c = 0; c < 4; c++)
        ch[c] = (u32) hegel_draw_int (tc, 0, 50000);
      hw_traffic (all, all, ch);
      if (running)
        model += config == 0 ? all : ch[config - 1];
      break;
    }
    case 1:
      hw_timer_irq ();
      break;
    case 2:
      if (!running) break;
      h_pmu ()->pmu.read (&ev);
      HEGEL_ASSERT ((u64) local64_read (&ev.count) == model,
                    "op %d read: count %lld, cumulative traffic %llu", op,
                    local64_read (&ev.count), (unsigned long long) model);
      break;
    case 3:
      if (!running) break;
      hegel_note (tc, "stop(UPDATE)");
      h_pmu ()->pmu.stop (&ev, PERF_EF_UPDATE);
      running = 0;
      HEGEL_ASSERT ((u64) local64_read (&ev.count) == model,
                    "op %d stop: count %lld, cumulative traffic %llu", op,
                    local64_read (&ev.count), (unsigned long long) model);
      break;
    case 4:
      if (running) break;
      hegel_note (tc, "start(RELOAD)");
      h_pmu ()->pmu.start (&ev, PERF_EF_RELOAD);
      running = 1;
      break;
    }
    hegel_stop_span (tc, 0);
  }
  h_pmu ()->pmu.del (&ev, 0);
  snprintf (note, sizeof note, "del: count %lld, model %llu", local64_read (&ev.count),
            (unsigned long long) model);
  hegel_note (tc, note);
  HEGEL_ASSERT ((u64) local64_read (&ev.count) == model,
                "after del: count %lld, cumulative traffic %llu", local64_read (&ev.count),
                (unsigned long long) model);
}

int main (void)
{
  hegel_run_test_n (test_count_restart, 1000);
  return 0;
}
