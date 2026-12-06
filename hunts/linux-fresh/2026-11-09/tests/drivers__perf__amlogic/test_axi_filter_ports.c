/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* AXI port filters, port side (drivers/perf/amlogic/meson_g12_ddr_pmu.c
** dmc_g12_config_fiter), for a valid channel (config 1..chann_nr) and any
** config1 / config2 that event_init accepts (at most 4 bits in total; it
** checks neither the SoC capability mask nor the bit range):
**  - port p < 32 sets `1 << p` in the channel's port register: p == 31
**    shifts into the sign bit of int (undefined);
**  - port p >= 32 sets `1 << (p - 32)` in the sub-port register: config1
**    bit 63 gives a shift of 31, and every config2 bit (axi_id = bit + 64)
**    gives a shift of 32..95 - undefined, and on x86 it silently selects
**    sub-port (p - 32) mod 32 instead.
** Built with -fno-sanitize-recover=undefined: an undefined shift aborts the
** case.  Properties beyond "no UB": with main ports only, the port register
** holds exactly their bits and the sub-port register 0xffff; with sub-ports
** only (config1 bits 32..63), the port register is BIT(23) and the sub-port register
** exactly their bits. */
#include "h24_ddr.h"

static void test_ports (hegel_testcase *tc)
{
  const struct dmc_hw_info *hw = h_socs[hegel_draw_int (tc, 0, 2)];
  int chan = hegel_draw_int (tc, 0, hw->chann_nr - 1);
  int n = hegel_draw_int (tc, 1, MAX_AXI_PORTS_OF_CHANNEL), i;
  int shape = hegel_draw_int (tc, 0, 2); /* 0 main only, 1 sub only, 2 anything */
  u64 c1 = 0, c2 = 0;
  u32 want_rp = 0, want_rs = 0;
  struct perf_event ev;
  char note[128];

  for (i = 0; i < n; i++) {
    if (shape == 0) {
      c1 |= 1ull << hegel_draw_int (tc, 0, 31);
    } else if (shape == 1) {
      c1 |= 1ull << hegel_draw_int (tc, 32, 63);
    } else if (hegel_draw_bool (tc)) {
      c1 |= 1ull << hegel_draw_int (tc, 0, 63);
    } else {
      c2 |= 1ull << hegel_draw_int (tc, 0, 63);
    }
  }
  snprintf (note, sizeof note, "channel=%d config1=0x%016llx config2=0x%016llx", chan,
            (unsigned long long) c1, (unsigned long long) c2);
  hegel_note (tc, note);

  HEGEL_ASSERT (h_create (hw) == 0, "probe failed");
  HEGEL_ASSERT (h_event_init (&ev, (u64) chan + 1, c1, c2) == 0, "event_init rejected");
  h_pmu ()->pmu.add (&ev, PERF_EF_START);

  if (shape == 0) {
    for (i = 0; i < 32; i++)
      if (c1 & (1ull << i))
        want_rp |= (u32) 1 << i;
    HEGEL_ASSERT (h_regs[2 * chan + 1] == want_rp, "port register 0x%08x, ports 0x%08x",
                  h_regs[2 * chan + 1], want_rp);
    HEGEL_ASSERT (h_regs[2 * chan + 2] == 0xffff, "sub-port register 0x%08x",
                  h_regs[2 * chan + 2]);
  } else if (shape == 1) {
    for (i = 32; i < 64; i++)
      if (c1 & (1ull << i))
        want_rs |= (u32) 1 << (i - 32);
    HEGEL_ASSERT (h_regs[2 * chan + 1] == (u32) BIT (23), "port register 0x%08x",
                  h_regs[2 * chan + 1]);
    HEGEL_ASSERT (h_regs[2 * chan + 2] == want_rs, "sub-port register 0x%08x, sub-ports 0x%08x",
                  h_regs[2 * chan + 2], want_rs);
  }
  h_pmu ()->pmu.del (&ev, 0);
}

int main (void)
{
  hegel_run_test_n (test_ports, 1000);
  return 0;
}
