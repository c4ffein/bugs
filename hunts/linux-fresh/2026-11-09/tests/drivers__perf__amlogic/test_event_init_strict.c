/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* What meson_ddr_perf_event_init (drivers/perf/amlogic) lets through that
** the rest of the driver cannot honour.  The PMU advertises, per SoC:
**   events total_rw_bytes and chan_1..chan_<chann_nr>_rw_bytes (config
**   0..chann_nr, fill_event_attr), and AXI port bits in config1/config2
**   only where hw_info->capability[] has them (format attrs hidden
**   otherwise, meson_ddr_perf_format_attr_visible).
** event_init checks neither: config 5..8 or >= COUNTER_MAX_ID counts
** nothing (and config 5 corrupts CTRL0, see test_axi_filter_channel.c),
** and ports outside the capability or in config2 (capability[1] == 0 on
** every SoC here) are programmed anyway (UB shifts, test_axi_filter_ports.c).
** Property: an accepted counting event has config <= chann_nr, config1 a
** subset of capability[0] and config2 a subset of capability[1] (for the
** total event the filter bits are ignored, so only the config is checked). */
#include "h24_ddr.h"

static void test_strict (hegel_testcase *tc)
{
  int soc = hegel_draw_int (tc, 0, 2);
  const struct dmc_hw_info *hw = h_socs[soc];
  u64 config = (u64) hegel_draw_int (tc, 0, 15);
  u64 c1 = 0, c2 = 0;
  int n = hegel_draw_int (tc, 0, 4), r;
  struct perf_event ev;
  char note[128];

  for (int i = 0; i < n; i++) {
    if (hegel_draw_int (tc, 0, 3))
      c1 |= 1ull << hegel_draw_int (tc, 0, 63);
    else
      c2 |= 1ull << hegel_draw_int (tc, 0, 63);
  }
  snprintf (note, sizeof note, "soc=%d config=%llu c1=0x%llx c2=0x%llx", soc,
            (unsigned long long) config, (unsigned long long) c1, (unsigned long long) c2);
  hegel_note (tc, note);
  HEGEL_ASSERT (h_create (hw) == 0, "probe failed");
  r = h_event_init (&ev, config, c1, c2);
  if (r != 0)
    return;
  HEGEL_ASSERT (config <= (u64) hw->chann_nr,
                "event_init accepted config %llu but the PMU has %d channels",
                (unsigned long long) config, hw->chann_nr);
  if (config != ALL_CHAN_COUNTER_ID) {
    HEGEL_ASSERT ((c1 & ~hw->capability[0]) == 0,
                  "event_init accepted config1 bits 0x%llx outside capability 0x%llx",
                  (unsigned long long) (c1 & ~hw->capability[0]),
                  (unsigned long long) hw->capability[0]);
    HEGEL_ASSERT ((c2 & ~hw->capability[1]) == 0,
                  "event_init accepted config2 bits 0x%llx outside capability 0x%llx",
                  (unsigned long long) (c2 & ~hw->capability[1]),
                  (unsigned long long) hw->capability[1]);
  }
}

int main (void)
{
  hegel_run_test_n (test_strict, 500);
  return 0;
}
