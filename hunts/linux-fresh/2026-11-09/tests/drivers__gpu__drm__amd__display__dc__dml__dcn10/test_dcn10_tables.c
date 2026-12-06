/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Sanity of the DCN 1.0 DML tables the file exports (dcn1_0_ip,
** dcn1_0_soc), as the DML formulas consume them: latencies and sizes
** positive, self-refresh enter+exit >= exit, percentages within (0, 100],
** scaler ratios/taps >= 1, the DPP count at least the 3 that the DCN 1.01
** override reduces it to, line buffer bits a whole number of bytes, a
** non-fixed line-buffer bpp marked as such.  One case is enough (no
** draws); the run makes it once. */
#include "dcn10_harness.h"

static void test_tables (hegel_testcase *tc)
{
  const struct _vcs_dpi_ip_params_st *ip = &dcn1_0_ip;
  const struct _vcs_dpi_soc_bounding_box_st *soc = &dcn1_0_soc;
  (void) tc;

  HEGEL_ASSERT (soc->sr_exit_time_us > 0 && soc->sr_enter_plus_exit_time_us >= soc->sr_exit_time_us,
                "self refresh times %f / %f", soc->sr_exit_time_us, soc->sr_enter_plus_exit_time_us);
  HEGEL_ASSERT (soc->urgent_latency_us > 0 && soc->writeback_latency_us > 0
                && soc->dram_clock_change_latency_us > 0, "latencies must be positive");
  HEGEL_ASSERT (soc->ideal_dram_bw_after_urgent_percent > 0
                && soc->ideal_dram_bw_after_urgent_percent <= 100, "ideal DRAM bw %% %f",
                soc->ideal_dram_bw_after_urgent_percent);
  HEGEL_ASSERT (soc->downspread_percent >= 0 && soc->downspread_percent < 100, "downspread %f",
                soc->downspread_percent);
  HEGEL_ASSERT (soc->num_chans >= 1 && soc->num_banks >= 1 && soc->return_bus_width_bytes > 0
                && soc->max_request_size_bytes > 0 && soc->vmm_page_size_bytes > 0,
                "soc counts and sizes must be positive");
  HEGEL_ASSERT (ip->max_num_dpp >= 3 && ip->max_num_wb >= 1, "dpp %u wb %u", ip->max_num_dpp,
                ip->max_num_wb);
  HEGEL_ASSERT (ip->max_hscl_ratio >= 1 && ip->max_vscl_ratio >= 1 && ip->max_hscl_taps >= 1
                && ip->max_vscl_taps >= 1, "scaler limits below 1");
  HEGEL_ASSERT (ip->line_buffer_size_bits % 8 == 0 && ip->line_buffer_size_bits > 0,
                "line buffer %u bits", ip->line_buffer_size_bits);
  HEGEL_ASSERT (ip->rob_buffer_size_kbytes > 0 && ip->det_buffer_size_kbytes > 0
                && ip->pixel_chunk_size_kbytes > 0, "buffer sizes must be positive");
  HEGEL_ASSERT (ip->IsLineBufferBppFixed || ip->LineBufferFixedBpp == (unsigned int) -1,
                "fixed-bpp value set while bpp is not fixed");
}

int main (void)
{
  hegel_run_test_n (test_tables, 1);
  return 0;
}
