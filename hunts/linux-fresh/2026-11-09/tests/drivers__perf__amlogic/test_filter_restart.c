/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* AXI filters across stop/start (drivers/perf/amlogic): add() programs the
** event's port filter, stop() calls dmc_pmu_disable -> dmc_g12_counter_disable,
** which clears every channel's port mapping, and start() only re-enables
** the monitor.  After a stop(UPDATE) / start(RELOAD) pair - which the perf
** core may issue at any time on a running event - a chan_k event counts
** with no port selected.
** Property: while a per-channel event is running, its channel's port and
** sub-port registers hold what add() programmed; checked right after add()
** and after every restart. */
#include "h24_ddr.h"

static void test_filter_restart (hegel_testcase *tc)
{
  const struct dmc_hw_info *hw = h_socs[hegel_draw_int (tc, 0, 2)];
  int chan = hegel_draw_int (tc, 0, hw->chann_nr - 1);
  int port = hegel_draw_int (tc, 0, 30);
  int cycles = hegel_draw_int (tc, 0, 3), i;
  struct perf_event ev;
  u32 rp, rs;
  char note[64];

  snprintf (note, sizeof note, "channel %d port %d, %d restarts", chan, port, cycles);
  hegel_note (tc, note);
  HEGEL_ASSERT (h_create (hw) == 0, "probe failed");
  HEGEL_ASSERT (h_event_init (&ev, (u64) chan + 1, 1ull << port, 0) == 0, "event_init");
  h_pmu ()->pmu.add (&ev, PERF_EF_START);
  rp = h_regs[2 * chan + 1];
  rs = h_regs[2 * chan + 2];
  HEGEL_ASSERT (rp == (u32) 1 << port, "after add: port register 0x%x", rp);
  for (i = 0; i < cycles; i++) {
    h_pmu ()->pmu.stop (&ev, PERF_EF_UPDATE);
    h_pmu ()->pmu.start (&ev, PERF_EF_RELOAD);
    HEGEL_ASSERT (hw_enabled (), "restart %d: monitor not enabled", i);
    HEGEL_ASSERT (h_regs[2 * chan + 1] == rp && h_regs[2 * chan + 2] == rs,
                  "restart %d: channel %d filter 0x%x/0x%x, add() programmed 0x%x/0x%x", i, chan,
                  h_regs[2 * chan + 1], h_regs[2 * chan + 2], rp, rs);
  }
  h_pmu ()->pmu.del (&ev, 0);
}

int main (void)
{
  hegel_run_test_n (test_filter_restart, 300);
  return 0;
}
