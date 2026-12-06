/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* fill_event_attr (drivers/perf/amlogic/meson_ddr_pmu_core.c) builds the
** sysfs "events" list: for the total event and each of hw_info->chann_nr
** channels, three attributes (event, .unit, .scale), then a NULL.  The
** destination is `static struct attribute *ddr_perf_events_attrs
** [COUNTER_MAX_ID * 3]` = 27 slots, while a full MAX_CHANNEL_NUM (8)
** channel description needs 3 * 9 + 1 = 28: the terminating NULL lands one
** past the array (ASan global-buffer-overflow).  The in-tree g12 SoCs use
** 4 channels, so this is latent for any hw_info with 8.
** Property: for chann_nr in 0..MAX_CHANNEL_NUM, the list holds exactly
** 3 * (chann_nr + 1) attributes named <ev>, <ev>.unit, <ev>.scale (ev =
** total_rw_bytes, chan_1_rw_bytes, ...), whose event show() prints
** "event=0x<id>", followed by NULL - all inside the array. */
#include "h24_ddr.h"

static void test_fill (hegel_testcase *tc)
{
  int n = hegel_draw_int (tc, 0, MAX_CHANNEL_NUM), i, k;
  struct dmc_hw_info hw = {
    .enable = dmc_g12_counter_enable,
    .disable = dmc_g12_counter_disable,
    .irq_handler = dmc_g12_irq_handler,
    .get_counters = dmc_g12_get_counters,
    .set_axi_filter = dmc_g12_set_axi_filter,
    .dmc_nr = 1,
    .chann_nr = n,
    .fmt_attr = g12_pmu_format_attrs,
    .capability = { 0, 0 },
  };
  struct ddr_pmu *pmu = calloc (1, sizeof *pmu);
  char name[48], page[PAGE_SIZE], note[32];
  struct attribute **a = ddr_perf_events_attrs;

  snprintf (note, sizeof note, "chann_nr=%d", n);
  hegel_note (tc, note);
  pmu->info.hw_info = &hw;
  fill_event_attr (pmu);

  for (k = 0; k <= n; k++) {
    if (k == 0)
      snprintf (name, sizeof name, "total_rw_bytes");
    else
      snprintf (name, sizeof name, "chan_%d_rw_bytes", k);
    for (i = 0; i < 3; i++) {
      struct attribute *at = a[3 * k + i];
      char want[64];
      snprintf (want, sizeof want, "%s%s", name, i == 0 ? "" : i == 1 ? ".unit" : ".scale");
      HEGEL_ASSERT (at != NULL, "slot %d is NULL, expected %s", 3 * k + i, want);
      HEGEL_ASSERT (strcmp (at->name, want) == 0, "slot %d is '%s', expected '%s'", 3 * k + i,
                    at->name, want);
    }
    {
      struct device_attribute *da = container_of (a[3 * k], struct device_attribute, attr);
      char want[32];
      da->show (NULL, da, page);
      snprintf (want, sizeof want, "event=0x%02x\n", k);
      HEGEL_ASSERT (strcmp (page, want) == 0, "event %d show() printed '%s'", k, page);
    }
  }
  HEGEL_ASSERT (a[3 * (n + 1)] == NULL, "list not NULL-terminated after %d entries",
                3 * (n + 1));
  free (pmu);
}

int main (void)
{
  hegel_run_test_n (test_fill, 200);
  return 0;
}
