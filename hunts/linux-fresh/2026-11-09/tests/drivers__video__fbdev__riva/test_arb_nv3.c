/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* NV3 (RIVA 128) FIFO arbitration: nv3CalcArbitration and its wrapper
** nv3UpdateArbitrationSettings (riva_hw.c).
**
** Property A (wrapper, the configuration the driver really uses): for a
** plausible memory PLL and any pixel clock CalcVClock can produce on NV3
** (16..256 MHz) and depth 8/16/32, the outputs always get assigned and fit
** the hardware: *burst is the log2 of (burst bytes / 16) in 0..7 and *lwm
** (CR20, 8 bits) <= 255; no division by zero or bad shift (UBSan aborts).
**
** Property B (calculator, its whole input space: video on/off, graphics
** during video, media port, 64/128-bit memory, any latencies): it
** terminates, and when it reports valid the burst sizes are the ones it
** searched (graphics 128/64, video 128/64/32), video_lwm <= 128 (its own
** clamp), and graphics_lwm >> 3 fits the 8-bit CR20. */
#include "riva_harness.h"

static void test_nv3_update (hegel_testcase *tc)
{
  RIVA_HW_INST chip;
  u32 pramdac[0x600 / 4], pextdev[4];
  unsigned crystal = hegel_draw_int (tc, 0, 1) ? 14318 : 13500;
  unsigned vclk = (unsigned) hegel_draw_int (tc, 16000, 256000);
  static const unsigned depths[] = { 8, 16, 32 };
  unsigned depth = depths[hegel_draw_int (tc, 0, 2)];
  unsigned burst = 0xDEADu, lwm = 0xDEADu;
  char note[160];

  memset (&chip, 0, sizeof chip);
  memset (pramdac, 0, sizeof pramdac);
  memset (pextdev, 0, sizeof pextdev);
  chip.Architecture = NV_ARCH_03;
  chip.CrystalFreqKHz = crystal;
  chip.PRAMDAC0 = pramdac;
  chip.PEXTDEV = pextdev;
  pramdac[0x504 / 4] = riva_draw_pll (tc, crystal, 40000, 200000);   /* MCLK */
  pextdev[0] = (u32) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);

  snprintf (note, sizeof note, "vclk %u depth %u mpll 0x%08x crystal %u", vclk, depth,
            pramdac[0x504 / 4], crystal);
  hegel_note (tc, note);

  nv3UpdateArbitrationSettings (vclk, depth, &burst, &lwm, &chip);

  HEGEL_ASSERT (burst != 0xDEADu && lwm != 0xDEADu, "outputs left unassigned: burst 0x%x lwm 0x%x",
                burst, lwm);
  HEGEL_ASSERT (burst <= 7, "burst code %u does not fit 3 bits", burst);
  HEGEL_ASSERT (lwm <= 255, "lwm %u does not fit the 8-bit CR20", lwm);
}

static void test_nv3_calc (hegel_testcase *tc)
{
  nv3_fifo_info fifo;
  nv3_sim_state s;
  char note[256];

  memset (&s, 0, sizeof s);
  memset (&fifo, 0x5A, sizeof fifo);
  s.pix_bpp = (char) (8 << hegel_draw_int (tc, 0, 2));
  s.enable_video = (char) hegel_draw_int (tc, 0, 1);
  s.gr_during_vid = (char) hegel_draw_int (tc, 0, 1);
  s.enable_mp = (char) hegel_draw_int (tc, 0, 1);
  s.memory_width = hegel_draw_int (tc, 0, 1) ? 128 : 64;
  s.video_scale = hegel_draw_int (tc, 1, 4);
  s.pclk_khz = hegel_draw_int (tc, 16000, 256000);
  s.mclk_khz = hegel_draw_int (tc, 40000, 200000);
  s.mem_page_miss = hegel_draw_int (tc, 0, 20);
  s.mem_latency = hegel_draw_int (tc, 0, 20);
  s.mem_aligned = (char) hegel_draw_int (tc, 0, 1);

  snprintf (note, sizeof note, "bpp %d video %d gr_during_vid %d mp %d width %d scale %d "
            "pclk %d mclk %d miss %d lat %d aligned %d", s.pix_bpp, s.enable_video,
            s.gr_during_vid, s.enable_mp, s.memory_width, s.video_scale, s.pclk_khz,
            s.mclk_khz, s.mem_page_miss, s.mem_latency, s.mem_aligned);
  hegel_note (tc, note);

  alarm (5);                    /* a hang becomes SIGALRM: a shrinkable crash */
  nv3CalcArbitration (&fifo, &s);
  alarm (0);

  HEGEL_ASSERT (fifo.valid == 0 || fifo.valid == 1, "valid is %d", fifo.valid);
  if (!fifo.valid)
    return;
  HEGEL_ASSERT (fifo.graphics_burst_size == 128 || fifo.graphics_burst_size == 64,
                "graphics burst %d was never searched", fifo.graphics_burst_size);
  if (s.enable_video)
    HEGEL_ASSERT (fifo.video_burst_size == 128 || fifo.video_burst_size == 64
                  || fifo.video_burst_size == 32,
                  "video burst %d was never searched", fifo.video_burst_size);
  HEGEL_ASSERT (fifo.video_lwm >= 0 && fifo.video_lwm <= 128, "video lwm %d outside [0, 128]",
                fifo.video_lwm);
  HEGEL_ASSERT (fifo.graphics_lwm >= 0 && (fifo.graphics_lwm >> 3) <= 255,
                "graphics lwm %d does not fit CR20 once >> 3", fifo.graphics_lwm);
}

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_nv3_update, 1000);
  rc |= hegel_run_test_result_n (test_nv3_calc, 1000);
  return rc;
}
