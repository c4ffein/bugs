/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* meson_ddr_perf_event_init (drivers/perf/amlogic/meson_ddr_pmu_core.c), the
** gates it implements, as a model:
**   attr.type != pmu->type                       -> -ENOENT
**   sampling (sample_period != 0) or task-bound  -> -EOPNOTSUPP
**   cpu < 0                                      -> -EOPNOTSUPP
**   config != total and popcount(config1) + popcount(config2) > 4
**                                                -> -EOPNOTSUPP
**   otherwise 0, and event->cpu becomes the PMU's cpu.
** Property: the return value and the cpu rewrite match the model for any
** attr. (Whether more should be rejected is test_event_init_strict.c.) */
#include "h24_ddr.h"

static void test_gates (hegel_testcase *tc)
{
  struct perf_event ev;
  int wrong_type = hegel_draw_int (tc, 0, 5) == 0;
  int sampling = hegel_draw_int (tc, 0, 5) == 0;
  int task = hegel_draw_int (tc, 0, 5) == 0;
  int cpu = hegel_draw_int (tc, -2, 3);
  u64 config = hegel_draw_u64 (tc, 0, hegel_draw_bool (tc) ? 12 : UINT64_MAX);
  u64 c1 = hegel_draw_u64 (tc, 0, UINT64_MAX), c2 = 0;
  int exp, r, sparse = hegel_draw_bool (tc);
  char note[160];

  if (sparse) {
    int n = hegel_draw_int (tc, 0, 6);
    c1 = 0;
    for (int i = 0; i < n; i++) {
      if (hegel_draw_bool (tc))
        c1 |= 1ull << hegel_draw_int (tc, 0, 63);
      else
        c2 |= 1ull << hegel_draw_int (tc, 0, 63);
    }
  }
  HEGEL_ASSERT (h_create (h_socs[0]) == 0, "probe failed");
  h_pmu ()->cpu = 2;
  memset (&ev, 0, sizeof ev);
  ev.pmu = &h_pmu ()->pmu;
  ev.attr.type = (u32) h_pmu ()->pmu.type + (wrong_type ? 1 : 0);
  ev.attr.sample_period = sampling ? 4000 : 0;
  ev.attach_state = task ? PERF_ATTACH_TASK : 0;
  ev.cpu = cpu;
  ev.attr.config = config;
  ev.attr.config1 = c1;
  ev.attr.config2 = c2;
  snprintf (note, sizeof note, "type%s sampling=%d task=%d cpu=%d config=%llu c1=%llx c2=%llx",
            wrong_type ? "(wrong)" : "", sampling, task, cpu, (unsigned long long) config,
            (unsigned long long) c1, (unsigned long long) c2);
  hegel_note (tc, note);

  if (wrong_type)
    exp = -ENOENT;
  else if (sampling || task || cpu < 0)
    exp = -EOPNOTSUPP;
  else if (config != ALL_CHAN_COUNTER_ID &&
           __builtin_popcountll (c1) + __builtin_popcountll (c2) > MAX_AXI_PORTS_OF_CHANNEL)
    exp = -EOPNOTSUPP;
  else
    exp = 0;
  r = h_pmu ()->pmu.event_init (&ev);
  HEGEL_ASSERT (r == exp, "event_init returned %d, model %d", r, exp);
  if (r == 0)
    HEGEL_ASSERT (ev.cpu == 2, "accepted event cpu %d, PMU cpu is 2", ev.cpu);
  else
    HEGEL_ASSERT (ev.cpu == cpu, "rejected event's cpu rewritten to %d", ev.cpu);
}

int main (void)
{
  hegel_run_test_n (test_gates, 1000);
  return 0;
}
