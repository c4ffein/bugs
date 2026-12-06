/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* NV10..NV30 (GeForce 256 .. FX) FIFO arbitration: nv10CalcArbitration
** (riva_hw.c), with the inputs nv10UpdateArbitrationSettings and
** nForceUpdateArbitrationSettings give it (video and media port off).
**
** Properties, for pixel clocks 8..350 MHz, memory / core clocks
** 50..400 MHz, page miss 0..16, SDR/DDR, 64/128-bit memory, depth 8/16/32:
**   - it terminates (5 s alarm: a hang is a SIGALRM crash, shrinkable);
**   - valid => graphics burst a power of two in [32, 512], graphics_lwm in
**     [1024 - burst + 8, 1023], so the driver's lwm (>> 3) <= 127 fits CR20;
**   - valid => the watermark the timing model asks for, recomputed in
**     exact arithmetic, is <= 1023 + 8 (catches a wrapped 32-bit
**     us_crt * crtc_drain_rate passing as a small, clamped value).
**
** Half of the cases put the CRTC drain rate within a few percent of the
** 64-bit bus fill rate (8 bytes per NV clock), the band where the code's
** "width == 1" heuristic rewrites clwm and cbs. */
#include "riva_harness.h"

static void test_nv10_calc (hegel_testcase *tc)
{
  nv10_fifo_info fifo;
  nv10_sim_state s;
  char note[256];
  int band = hegel_draw_int (tc, 0, 1);
  int bpp_shift = band ? hegel_draw_int (tc, 1, 2) : hegel_draw_int (tc, 0, 2);

  memset (&s, 0, sizeof s);
  memset (&fifo, 0x5A, sizeof fifo);
  s.pix_bpp = (char) (8 << bpp_shift);
  s.enable_video = 0;
  s.enable_mp = 0;
  s.memory_type = (u32) hegel_draw_int (tc, 0, 1);
  s.memory_width = hegel_draw_int (tc, 0, 1) ? 128 : 64;
  s.mclk_khz = hegel_draw_int (tc, 50000, 400000);
  if (band) {
    /* pclk * bpp / 8 within [90%, 110%] of nvclk * 8 (16 / 32 bpp only:
    ** at 8 bpp the band needs pclk > 350 MHz) */
    int pct = hegel_draw_int (tc, 90, 110);
    int nvmax = (int) (350000LL * s.pix_bpp / 64 * 100 / pct);
    int64_t p;
    s.nvclk_khz = hegel_draw_int (tc, 50000, nvmax);
    p = (int64_t) s.nvclk_khz * 64 / s.pix_bpp * pct / 100 + hegel_draw_int (tc, -50, 50);
    hegel_assume (tc, p >= 8000 && p <= 350000);
    s.pclk_khz = (int) p;
  } else {
    s.nvclk_khz = hegel_draw_int (tc, 50000, 400000);
    s.pclk_khz = hegel_draw_int (tc, 8000, 350000);
  }
  s.mem_page_miss = (char) hegel_draw_int (tc, 0, 16);
  s.mem_latency = (char) hegel_draw_int (tc, 0, 15);
  s.mem_aligned = 1;

  snprintf (note, sizeof note, "bpp %d type %u width %d pclk %d mclk %d nvclk %d miss %d "
            "(drain/fill = %.3f)", s.pix_bpp, s.memory_type, s.memory_width, s.pclk_khz,
            s.mclk_khz, s.nvclk_khz, s.mem_page_miss,
            (double) s.pclk_khz * s.pix_bpp / 8 / ((double) s.nvclk_khz * 8));
  hegel_note (tc, note);

  alarm (5);
  nv10CalcArbitration (&fifo, &s);
  alarm (0);

  HEGEL_ASSERT (fifo.valid == 0 || fifo.valid == 1, "valid is %d", fifo.valid);
  if (!fifo.valid)
    return;
  {
    int cbs = fifo.graphics_burst_size;
    HEGEL_ASSERT (cbs >= 32 && cbs <= 512 && (cbs & (cbs - 1)) == 0, "graphics burst %d", cbs);
    HEGEL_ASSERT (fifo.graphics_lwm >= 1024 - cbs + 8 && fifo.graphics_lwm <= 1023,
                  "valid result with graphics lwm %d (burst %d)", fifo.graphics_lwm, cbs);
    HEGEL_ASSERT ((fifo.graphics_lwm >> 3) <= 255, "lwm does not fit CR20");
  }
  {
    /* mclk_extra never changes in this path: 31/42 on 128-bit memory
    ** without video, else 8/4 (32 bpp / other) */
    int64_t mclks = 1 + 1 + 5 + 2 + 2 + 7;
    int64_t mclk_extra, us_m, us_n, us_p, cpm, drain, clwm;
    if (s.memory_type == 0)
      mclks += s.memory_width == 64 ? 4 : 2;
    else
      mclks += s.memory_width == 64 ? 2 : 1;
    if (s.memory_width == 128)
      mclk_extra = s.pix_bpp == 32 ? 31 : 42;
    else
      mclk_extra = s.pix_bpp == 32 ? 8 : 4;
    us_m = (mclks + mclk_extra) * 1000000 / s.mclk_khz;
    us_n = 9LL * 1000000 / s.nvclk_khz;
    us_p = 4LL * 1000000 / s.pclk_khz;
    cpm = 2LL * s.mem_page_miss * 1000000 / s.mclk_khz;
    drain = (int64_t) s.pclk_khz * s.pix_bpp / 8;
    clwm = (cpm + us_m + us_n + us_p) * drain / 1000000 + 1;
    HEGEL_ASSERT (clwm <= 1023 + 8, "valid result, yet the model's watermark is %lld (> 1023): "
                  "32-bit overflow in us_crt * crtc_drain_rate?", (long long) clwm);
  }
}

int main (void)
{
  hegel_run_test_n (test_nv10_calc, 2000);
  return 0;
}
