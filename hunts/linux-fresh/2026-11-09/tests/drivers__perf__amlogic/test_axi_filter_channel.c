/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* AXI port filters, channel side (drivers/perf/amlogic): adding an event
** for chan_<k>_rw_bytes programs the port-select registers of monitor
** channel k-1 (CTRL1/2, 3/4, 5/6, 7/8 for channels 0..3) and nothing else.
** meson_ddr_set_axi_filter passes chann = config - 1 for every config in
** 1..8; dmc_g12_set_axi_filter guards with `channel > chann_nr`, so
** channel == chann_nr (4, i.e. config 5 = chan_5_rw_bytes, accepted by
** event_init) goes through, and dmc_g12_config_fiter indexes its
** 4-initialised rp[]/rs[] tables at [4] = 0 = DMC_MON_G12_CTRL0: the
** control register gets the port mask and then 0xffff.
** Property: after event_init succeeds, add() writes only CTRL<2c+1> /
** CTRL<2c+2> for a channel c < chann_nr; for configs naming no hardware
** channel it writes no register at all.  Main ports only (bits 0..30), so
** the shift issue of test_axi_filter_ports.c stays out of the way. */
#include "h24_ddr.h"

static void test_channel (hegel_testcase *tc)
{
  const struct dmc_hw_info *hw = h_socs[hegel_draw_int (tc, 0, 2)];
  u64 config = (u64) hegel_draw_int (tc, 0, COUNTER_MAX_ID + 2);
  int nports = hegel_draw_int (tc, 1, MAX_AXI_PORTS_OF_CHANNEL);
  u64 c1 = 0;
  struct perf_event ev;
  int r, i;
  char note[96];

  for (i = 0; i < nports; i++)
    c1 |= 1ull << hegel_draw_int (tc, 0, 30);
  snprintf (note, sizeof note, "config=%llu config1=0x%llx", (unsigned long long) config,
            (unsigned long long) c1);
  hegel_note (tc, note);

  HEGEL_ASSERT (h_create (hw) == 0, "probe failed");
  r = h_event_init (&ev, config, c1, 0);
  if (r != 0)
    return; /* rejected: nothing to check here */
  h_nwlog = 0;
  h_pmu ()->pmu.add (&ev, 0);
  for (i = 0; i < h_nwlog; i++) {
    int reg = h_wlog[i].reg;
    if (config >= 1 && config <= (u64) hw->chann_nr) {
      int c = (int) config - 1;
      HEGEL_ASSERT (reg == 2 * c + 1 || reg == 2 * c + 2,
                    "config %llu (channel %d): add() wrote 0x%x to register %d",
                    (unsigned long long) config, c, h_wlog[i].val, reg);
    } else {
      HEGEL_ASSERT (0, "config %llu names no hardware channel (chann_nr %d) but add() wrote "
                    "0x%x to register %d", (unsigned long long) config, hw->chann_nr,
                    h_wlog[i].val, reg);
    }
  }
  HEGEL_ASSERT ((h_regs[R_CTRL0] & BIT (31)) == 0, "add() without PERF_EF_START enabled the "
                "monitor (CTRL0 = 0x%x)", h_regs[R_CTRL0]);
  h_pmu ()->pmu.del (&ev, 0);
}

int main (void)
{
  hegel_run_test_n (test_channel, 1000);
  return 0;
}
