/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* NV4 (TNT / TNT2) FIFO arbitration: nv4CalcArbitration (riva_hw.c).
**
** For any plausible clocks (pixel clock 8..350 MHz as CalcVClock yields
** on NV4, memory and core clocks 50..250 MHz), CAS latency and page-miss
** values the PFB cfg1 register can encode (0..15, 0..16), 64/128-bit
** memory, depth 8/16/32, video and media port on or off:
**   - it terminates (5 s alarm) with no division by zero (UBSan);
**   - valid => graphics_lwm in [384, 519] (the clamp from below, the
**     overflow check from above), graphics burst 128, so the driver's
**     encoding gives burst code 3 and an lwm (>> 3) that fits CR20;
**   - valid with video => video_lwm (vlwm + 15) <= 255 + 15 and the video
**     burst one of 128/64/32. */
#include "riva_harness.h"

static void test_nv4_calc (hegel_testcase *tc)
{
  nv4_fifo_info fifo;
  nv4_sim_state s;
  char note[256];

  memset (&s, 0, sizeof s);
  memset (&fifo, 0x5A, sizeof fifo);
  s.pix_bpp = (char) (8 << hegel_draw_int (tc, 0, 2));
  s.enable_video = (char) hegel_draw_int (tc, 0, 1);
  s.enable_mp = (char) hegel_draw_int (tc, 0, 1);
  s.memory_width = hegel_draw_int (tc, 0, 1) ? 128 : 64;
  s.pclk_khz = hegel_draw_int (tc, 8000, 350000);
  s.mclk_khz = hegel_draw_int (tc, 50000, 250000);
  s.nvclk_khz = hegel_draw_int (tc, 50000, 250000);
  s.mem_latency = (char) hegel_draw_int (tc, 0, 15);
  s.mem_page_miss = (char) hegel_draw_int (tc, 0, 16);
  s.mem_aligned = 1;

  snprintf (note, sizeof note, "bpp %d video %d mp %d width %d pclk %d mclk %d nvclk %d "
            "cas %d miss %d", s.pix_bpp, s.enable_video, s.enable_mp, s.memory_width,
            s.pclk_khz, s.mclk_khz, s.nvclk_khz, s.mem_latency, s.mem_page_miss);
  hegel_note (tc, note);

  alarm (5);
  nv4CalcArbitration (&fifo, &s);
  alarm (0);

  HEGEL_ASSERT (fifo.valid == 0 || fifo.valid == 1, "valid is %d", fifo.valid);
  if (!fifo.valid)
    return;
  HEGEL_ASSERT (fifo.graphics_burst_size == 128, "graphics burst %d", fifo.graphics_burst_size);
  HEGEL_ASSERT (fifo.graphics_lwm >= 384 && fifo.graphics_lwm <= 519,
                "valid result with graphics lwm %d outside [384, 519]", fifo.graphics_lwm);
  HEGEL_ASSERT ((fifo.graphics_lwm >> 3) <= 255, "lwm %d does not fit CR20", fifo.graphics_lwm);
  if (!s.enable_video) {
    /* The CRTC watermark the timing model asks for, in exact arithmetic,
    ** with the smallest margin the search can end on (mclk_extra = 0): a
    ** lower bound of the one a valid result was checked against (<= 519).
    ** If 32-bit arithmetic wrapped, the kernel's value went negative, got
    ** clamped to 384 and passed as valid. */
    int64_t mclks = 13 + s.mem_latency + (s.enable_mp ? 4 : 0);
    int64_t us_m = mclks * 1000000 / s.mclk_khz;
    int64_t us_n = 10LL * 1000000 / s.nvclk_khz;
    int64_t us_p = 10LL * 1000000 / s.pclk_khz;
    int64_t cpm = 3LL * s.mem_page_miss * 1000000 / s.mclk_khz;
    int64_t drain = (int64_t) s.pclk_khz * s.pix_bpp / 8;
    int64_t clwm_lb = (cpm + us_m + us_n + us_p) * drain / 1000000 + 1;
    HEGEL_ASSERT (clwm_lb <= 519, "valid result, yet the watermark the model needs is at least "
                  "%lld (> 519): 32-bit overflow in us_crt * crtc_drain_rate?",
                  (long long) clwm_lb);
  }
  if (s.enable_video) {
    HEGEL_ASSERT (fifo.video_burst_size == 128 || fifo.video_burst_size == 64
                  || fifo.video_burst_size == 32, "video burst %d", fifo.video_burst_size);
    HEGEL_ASSERT (fifo.video_lwm >= 128 + 15 && fifo.video_lwm <= 255 + 15,
                  "valid result with video lwm %d", fifo.video_lwm);
  }
}

int main (void)
{
  hegel_run_test_n (test_nv4_calc, 2000);
  return 0;
}
