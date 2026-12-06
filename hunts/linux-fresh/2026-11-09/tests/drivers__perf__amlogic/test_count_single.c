/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Counting, one event, one uninterrupted add(START) .. del (drivers/perf/
** amlogic): the monitor's period counters are folded into pmu->counters by
** the timer irq (dmc_irq_handler) and read() adds what is still in the
** registers (meson_ddr_perf_event_update).
** Property: at every read() and at del(), event->count equals the traffic
** the event's counter saw since start: all grants for total_rw_bytes,
** channel k-1's grants for chan_k_rw_bytes; after del() the monitor is
** disabled and every channel's port filter is cleared.
** Sequences mix traffic bursts, timer irqs and reads. */
#include "h24_ddr.h"

static void test_count_single (hegel_testcase *tc)
{
  const struct dmc_hw_info *hw = h_socs[hegel_draw_int (tc, 0, 2)];
  u64 config = (u64) hegel_draw_int (tc, 0, hw->chann_nr);
  int nops = hegel_draw_int (tc, 0, 40), op, c;
  u64 tot_all = 0, tot_ch[4] = { 0 }, want;
  struct perf_event ev;
  char note[96];

  HEGEL_ASSERT (h_create (hw) == 0, "probe failed");
  HEGEL_ASSERT (h_event_init (&ev, config, 0x1, 0) == 0, "event_init rejected config %llu",
                (unsigned long long) config);
  h_pmu ()->pmu.add (&ev, PERF_EF_START);

  for (op = 0; op < nops; op++) {
    int kind = hegel_draw_int (tc, 0, 2);
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    if (kind == 0) {
      u32 all = (u32) hegel_draw_int (tc, 0, 100000);
      u32 req = (u32) hegel_draw_int (tc, 0, 100000);
      u32 ch[4];
      for (c = 0; c < 4; c++)
        ch[c] = (u32) hegel_draw_int (tc, 0, 100000);
      hw_traffic (all, req, ch);
      tot_all += all;
      for (c = 0; c < 4; c++)
        tot_ch[c] += ch[c];
    } else if (kind == 1) {
      hw_timer_irq ();
      hegel_note (tc, "timer irq");
    } else {
      h_pmu ()->pmu.read (&ev);
      want = config == 0 ? tot_all : tot_ch[config - 1];
      snprintf (note, sizeof note, "read: count %lld, model %llu",
                local64_read (&ev.count), (unsigned long long) want);
      hegel_note (tc, note);
      HEGEL_ASSERT ((u64) local64_read (&ev.count) == want,
                    "op %d read: count %lld, traffic on the counter %llu", op,
                    local64_read (&ev.count), (unsigned long long) want);
    }
    hegel_stop_span (tc, 0);
  }
  h_pmu ()->pmu.del (&ev, 0);
  want = config == 0 ? tot_all : tot_ch[config - 1];
  HEGEL_ASSERT ((u64) local64_read (&ev.count) == want, "after del: count %lld, model %llu",
                local64_read (&ev.count), (unsigned long long) want);
  HEGEL_ASSERT (!hw_enabled (), "monitor still enabled after del");
  for (c = 0; c < hw->chann_nr; c++)
    HEGEL_ASSERT (h_regs[2 * c + 1] == 0 && h_regs[2 * c + 2] == 0,
                  "channel %d filters not cleared (0x%x 0x%x)", c, h_regs[2 * c + 1],
                  h_regs[2 * c + 2]);
}

int main (void)
{
  hegel_run_test_n (test_count_single, 1000);
  return 0;
}
