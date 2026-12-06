/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* dcn10_resource_construct_fp's memory configuration, for every VRAM width
** a DCN 1.0 APU can report (0 .. 191 bits: up to two 64-bit DDR4 channels),
** any revision and version:
**   - number_of_channels ends in {1, 2}: width / 64 when that is 1 or 2,
**     and 2 for the "old sbios" width 0..63; no ASSERT fires;
**   - one channel: the four fabric/DRAM bandwidths are the single-channel
**     ones, strictly decreasing from vmax0p9 to vmin0p65 (higher voltage
**     state, more bandwidth), vmax0p9 = 20.80 on RV1 F0 parts (rev 0xF0 ..
**     0xFE) else 19.2;
**   - two channels: vnom/vmid/vmin are left as they were, vmax0p9 is
**     41.60 on RV1 F0 and untouched otherwise;
**   - RV1 F0: urgent latency 3 us and DMCU disabled; DCN 1.01: 3 DPPs in
**     both the DCN and the DML IP tables, DRAM clock-change latency 23 us. */
#include "dcn10_harness.h"

static void test_channels (hegel_testcase *tc)
{
  struct dcn_case *c = hegel_alloc (tc, sizeof *c), *b = hegel_alloc (tc, sizeof *c);
  uint32_t rev;
  bool f0, v101;
  int want;

  memset (&dcn_w, 0, sizeof dcn_w);
  dcn_draw_case (tc, c, 0, 191);
  dcn_note_case (tc, c);
  memcpy (b, c, sizeof *c);
  rev = c->ctx.asic_id.hw_internal_rev;
  f0 = rev >= 0xF0 && rev < 0xFF;
  v101 = c->ctx.dce_version == DCN_VERSION_1_01;
  dcn_w.fp_depth = 1;
  dcn10_resource_construct_fp (&c->dc);

  want = (int) (c->ctx.asic_id.vram_width / 64);
  if (want == 0)
    want = 2;
  HEGEL_ASSERT (c->soc.number_of_channels == want, "vram width %u: %d channels, expected %d",
                c->ctx.asic_id.vram_width, c->soc.number_of_channels, want);
  HEGEL_ASSERT (dcn_w.asserts == 0, "ASSERT for a valid width: %s", dcn_w.assert_site);

  if (want == 1) {
    HEGEL_ASSERT (c->soc.fabric_and_dram_bandwidth_vmax0p9 == (f0 ? 20.80f : 19.2f),
                  "1 channel: vmax0p9 %f", (double) c->soc.fabric_and_dram_bandwidth_vmax0p9);
    HEGEL_ASSERT (c->soc.fabric_and_dram_bandwidth_vmax0p9 > c->soc.fabric_and_dram_bandwidth_vnom0p8
                  && c->soc.fabric_and_dram_bandwidth_vnom0p8 > c->soc.fabric_and_dram_bandwidth_vmid0p72
                  && c->soc.fabric_and_dram_bandwidth_vmid0p72 > c->soc.fabric_and_dram_bandwidth_vmin0p65
                  && c->soc.fabric_and_dram_bandwidth_vmin0p65 > 0,
                  "1 channel: bandwidths not decreasing with voltage: %f %f %f %f",
                  (double) c->soc.fabric_and_dram_bandwidth_vmax0p9,
                  (double) c->soc.fabric_and_dram_bandwidth_vnom0p8,
                  (double) c->soc.fabric_and_dram_bandwidth_vmid0p72,
                  (double) c->soc.fabric_and_dram_bandwidth_vmin0p65);
  } else {
    HEGEL_ASSERT (!memcmp (&c->soc.fabric_and_dram_bandwidth_vnom0p8,
                           &b->soc.fabric_and_dram_bandwidth_vnom0p8, 3 * sizeof (float)),
                  "2 channels: vnom/vmid/vmin bandwidths changed");
    if (f0)
      HEGEL_ASSERT (c->soc.fabric_and_dram_bandwidth_vmax0p9 == 41.60f, "2 channels F0: vmax0p9 %f",
                    (double) c->soc.fabric_and_dram_bandwidth_vmax0p9);
    else
      HEGEL_ASSERT (!memcmp (&c->soc.fabric_and_dram_bandwidth_vmax0p9,
                             &b->soc.fabric_and_dram_bandwidth_vmax0p9, sizeof (float)),
                    "2 channels, not F0: vmax0p9 changed");
  }
  if (f0) {
    HEGEL_ASSERT (c->soc.urgent_latency == 3 && c->dc.debug.disable_dmcu,
                  "RV1 F0: urgent latency %f, dmcu disabled %d", (double) c->soc.urgent_latency,
                  (int) c->dc.debug.disable_dmcu);
  }
  if (v101) {
    HEGEL_ASSERT (c->ip.max_num_dpp == 3 && c->dc.dml.ip.max_num_dpp == 3,
                  "DCN 1.01: %d / %u DPPs", c->ip.max_num_dpp, c->dc.dml.ip.max_num_dpp);
    HEGEL_ASSERT (c->soc.dram_clock_change_latency == 23, "DCN 1.01: dram clock change %f",
                  (double) c->soc.dram_clock_change_latency);
  }
}

int main (void)
{
  hegel_run_test_n (test_channels, 1000);
  return 0;
}
