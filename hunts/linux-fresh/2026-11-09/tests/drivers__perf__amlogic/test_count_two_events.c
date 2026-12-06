/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Two events on one meson DDR PMU (drivers/perf/amlogic), e.g.
** `perf stat -a -e meson_ddr_bw/total_rw_bytes/,meson_ddr_bw/chan_1_rw_bytes/`.
** The PMU keeps one shared pmu->counters and one enable state: each
** start() zeroes the shared counters, the first stop()/del() disables (and
** clears) the monitor for both, and read() stores an absolute value.  An
** event's count therefore depends on what the other event does.
** Property: each event's count, at every read and at its del, equals the
** traffic on its own counter while it was added and started - independent
** of the other event's add/del. */
#include "h24_ddr.h"

struct hev { struct perf_event ev; u64 config; int on, used; u64 model; };

static u64 pick (u64 config, u32 all, const u32 ch[4])
{
  return config == 0 ? all : ch[config - 1];
}

static void test_two (hegel_testcase *tc)
{
  const struct dmc_hw_info *hw = h_socs[hegel_draw_int (tc, 0, 2)];
  struct hev e[2];
  int nops = hegel_draw_int (tc, 0, 30), op, i, c;
  char note[96];

  HEGEL_ASSERT (h_create (hw) == 0, "probe failed");
  for (i = 0; i < 2; i++) {
    e[i].config = (u64) hegel_draw_int (tc, 0, hw->chann_nr);
    HEGEL_ASSERT (h_event_init (&e[i].ev, e[i].config, 0x1, 0) == 0, "event_init");
    e[i].on = e[i].used = 0;
    e[i].model = 0;
  }
  snprintf (note, sizeof note, "events: config %llu and %llu",
            (unsigned long long) e[0].config, (unsigned long long) e[1].config);
  hegel_note (tc, note);
  h_pmu ()->pmu.add (&e[0].ev, PERF_EF_START);
  e[0].on = e[0].used = 1;

  for (op = 0; op < nops; op++) {
    int kind = hegel_draw_int (tc, 0, 4);
    int w = hegel_draw_int (tc, 0, 1);
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    switch (kind) {
    case 0: { /* traffic */
      u32 all = (u32) hegel_draw_int (tc, 0, 50000), ch[4];
      for (c = 0; c < 4; c++)
        ch[c] = (u32) hegel_draw_int (tc, 0, 50000);
      hw_traffic (all, all, ch);
      for (i = 0; i < 2; i++)
        if (e[i].on)
          e[i].model += pick (e[i].config, all, ch);
      break;
    }
    case 1:
      hw_timer_irq ();
      break;
    case 2: /* read */
      if (!e[w].on) break;
      h_pmu ()->pmu.read (&e[w].ev);
      HEGEL_ASSERT ((u64) local64_read (&e[w].ev.count) == e[w].model,
                    "op %d read of event %d: count %lld, its traffic %llu", op, w,
                    local64_read (&e[w].ev.count), (unsigned long long) e[w].model);
      break;
    case 3: /* add the other one */
      if (e[w].on || e[w].used) break; /* each event is added at most once */
      snprintf (note, sizeof note, "op %d: add event %d", op, w);
      hegel_note (tc, note);
      h_pmu ()->pmu.add (&e[w].ev, PERF_EF_START);
      e[w].on = e[w].used = 1;
      break;
    case 4: /* del */
      if (!e[w].on) break;
      snprintf (note, sizeof note, "op %d: del event %d", op, w);
      hegel_note (tc, note);
      h_pmu ()->pmu.del (&e[w].ev, 0);
      e[w].on = 0;
      HEGEL_ASSERT ((u64) local64_read (&e[w].ev.count) == e[w].model,
                    "op %d del of event %d: count %lld, its traffic %llu", op, w,
                    local64_read (&e[w].ev.count), (unsigned long long) e[w].model);
      break;
    }
    hegel_stop_span (tc, 0);
  }
  for (i = 0; i < 2; i++)
    if (e[i].on) {
      h_pmu ()->pmu.del (&e[i].ev, 0);
      HEGEL_ASSERT ((u64) local64_read (&e[i].ev.count) == e[i].model,
                    "final del of event %d: count %lld, its traffic %llu", i,
                    local64_read (&e[i].ev.count), (unsigned long long) e[i].model);
    }
}

int main (void)
{
  hegel_run_test_n (test_two, 1000);
  return 0;
}
