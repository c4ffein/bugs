/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* CalcVClock (riva_hw.c): pick the PLL M/N/P closest to the requested
** pixel clock, with the VCO (clockIn << P) inside [128 MHz, MaxVClock].
**
** Properties, for every crystal / arch the driver supports and every
** clockIn (as rivafb computes it, 1e9 / pixclock, or any int):
**   - success  <=> some (M, N, P) of the search space exists, computed in
**     exact (64-bit) arithmetic;
**   - on success the outputs are a real PLL setting: M, N, P inside the
**     search space, clockOut == (crystal * N / M) >> P, and the VCO
**     clockIn << P (exact) really is in range;
**   - |clockOut - clockIn| is the minimum over that space (differential
**     against an exact-arithmetic search of the same space). */
#include "riva_harness.h"

struct ref_pll { int ok; unsigned m, n, p, clk, delta; };

/* Exact-arithmetic search of CalcVClock's own space (same M, P ranges, N
** = floor, first minimum wins). */
static struct ref_pll ref_calc_vclock (unsigned vclk, unsigned crystal, unsigned max_khz,
                                       int nv3)
{
  struct ref_pll r = { 0, 0, 0, 0, 0, 0xFFFFFFFFu };
  unsigned low_m = crystal == 13500 ? 7 : 8;
  unsigned high_m = (crystal == 13500 ? 13 : 14) - (nv3 ? 1 : 0);
  unsigned high_p = 4 - (nv3 ? 1 : 0);
  unsigned p, m;
  for (p = 0; p <= high_p; p++) {
    uint64_t vco = (uint64_t) vclk << p;
    if (vco < 128000 || vco > max_khz)
      continue;
    for (m = low_m; m <= high_m; m++) {
      uint64_t n = vco * m / crystal;
      uint64_t f, d;
      if (n > 255)
        continue;
      f = ((uint64_t) crystal * n / m) >> p;
      d = f > vclk ? f - vclk : vclk - f;
      if (d < r.delta) {
        r.ok = 1; r.m = m; r.n = (unsigned) n; r.p = p; r.clk = (unsigned) f;
        r.delta = (unsigned) d;
      }
    }
  }
  return r;
}

static void test_calc_vclock (hegel_testcase *tc)
{
  static const unsigned crystals[] = { 13500, 14318, 27000 };
  RIVA_HW_INST chip;
  int clock_in, clk = -1, m = -1, n = -1, p = -1, ok;
  int mode, nv3;
  unsigned crystal, low_m, high_m, high_p;
  struct ref_pll r;
  char note[256];

  memset (&chip, 0, sizeof chip);
  nv3 = hegel_draw_int (tc, 0, 1);
  chip.Architecture = nv3 ? NV_ARCH_03 : (U032) NV_ARCH_04;
  /* NV3 boards have a 13.5 or 14.318 MHz crystal; 27 MHz is NV17+ only */
  crystal = crystals[hegel_draw_int (tc, 0, nv3 ? 1 : 2)];
  chip.CrystalFreqKHz = crystal;
  chip.MaxVClockFreqKHz = nv3 ? 256000 : 350000;

  mode = hegel_draw_int (tc, 0, 2);
  if (mode == 0) {                      /* rivafb: dotClock = 1e9 / pixclock */
    unsigned pixclock = (unsigned) hegel_draw_u64 (tc, 1, 0xFFFFFFFFu);
    clock_in = (int) (1000000000u / pixclock);
  } else if (mode == 1) {               /* realistic pixel clocks */
    clock_in = hegel_draw_int (tc, 0, 400000);
  } else {                              /* the whole int contract */
    clock_in = hegel_draw_int (tc, 0, INT_MAX);
  }

  snprintf (note, sizeof note, "arch %s crystal %u max %u clockIn %d", nv3 ? "NV3" : "NV4+",
            crystal, chip.MaxVClockFreqKHz, clock_in);
  hegel_note (tc, note);

  ok = CalcVClock (clock_in, &clk, &m, &n, &p, &chip);
  r = ref_calc_vclock ((unsigned) clock_in, crystal, chip.MaxVClockFreqKHz, nv3);

  snprintf (note, sizeof note, "kernel ok=%d M=%d N=%d P=%d clk=%d | ref ok=%d M=%u N=%u P=%u "
            "clk=%u", ok, m, n, p, clk, r.ok, r.m, r.n, r.p, r.clk);
  hegel_note (tc, note);

  HEGEL_ASSERT (!!ok == r.ok, "CalcVClock success %d but an exact search says %d", ok, r.ok);
  if (!ok)
    return;

  low_m = crystal == 13500 ? 7 : 8;
  high_m = (crystal == 13500 ? 13 : 14) - nv3;
  high_p = 4 - nv3;
  HEGEL_ASSERT (m >= (int) low_m && m <= (int) high_m, "M %d outside [%u, %u]", m, low_m, high_m);
  HEGEL_ASSERT (p >= 0 && p <= (int) high_p, "P %d outside [0, %u]", p, high_p);
  HEGEL_ASSERT (n >= 1 && n <= 255, "N %d outside [1, 255]", n);
  HEGEL_ASSERT ((unsigned) clk == ((crystal * (unsigned) n / (unsigned) m) >> p),
                "clockOut %d is not the PLL output of M=%d N=%d P=%d", clk, m, n, p);
  {
    uint64_t vco = (uint64_t) (unsigned) clock_in << p;
    HEGEL_ASSERT (vco >= 128000 && vco <= chip.MaxVClockFreqKHz,
                  "VCO clockIn << P = %llu outside [128000, %u]", (unsigned long long) vco,
                  chip.MaxVClockFreqKHz);
  }
  {
    unsigned d = (unsigned) clk > (unsigned) clock_in ? (unsigned) clk - (unsigned) clock_in
                                                      : (unsigned) clock_in - (unsigned) clk;
    HEGEL_ASSERT (d == r.delta, "error %u, the best of the same space is %u", d, r.delta);
  }
}

int main (void)
{
  hegel_run_test_n (test_calc_vclock, 2000);
  return 0;
}
