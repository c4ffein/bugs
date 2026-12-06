/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Sky1 audss divider ops (power-of-two, 2-bit fields: divisors 1,2,4,8),
** run through the kernel's generic divider helpers:
**   1. determine_rate(target, parent) returns the highest ceil(parent/d)
**      not above target (d in {1,2,4,8}), or ceil(parent/8) when none is,
**      and leaves the parent rate alone (no CLK_SET_RATE_PARENT);
**   2. set_rate(determined, parent) succeeds, touches only the divider
**      field, and recalc_rate(parent) then equals the determined rate;
**   3. set_rate(arbitrary rate) either fails and leaves the register
**      untouched, or programs a divisor whose rate is <= the request
**      (unless even /8 is too fast).
** Rates stay in [1000, 4e9]: below ~50 Hz the generic helpers' ceil/ceil
** round trip is lossy, above 2^32 do_div truncates its divisor — both are
** properties of drivers/clk/clk-divider.c, not of this driver. */
#include "sky1_harness.h"

static int g_div_idx[64];

static const struct composite_clk_cfg *pick_div (hegel_testcase *tc, struct hshim_composite **out)
{
  int n = sky1_cfgs_with (SKY1_DIV, g_div_idx);
  if (n == 0)
    hegel_health_fail ("no divider in the table");
  const struct composite_clk_cfg *cfg = &sky1_audss_clks[g_div_idx[hegel_draw_int (tc, 0, n - 1)]];
  struct hshim_composite *c = sky1_clk (cfg->id);
  HEGEL_ASSERT (c && c->rate_hw, "%s: no divider component registered", cfg->name);
  *out = c;
  return cfg;
}

static unsigned long ceil_div (unsigned long a, unsigned long b) { return (a + b - 1) / b; }

static void test_determine_set_recalc (hegel_testcase *tc)
{
  sky1_world_reset ();
  sky1_probe_ok ();
  struct hshim_composite *c;
  const struct composite_clk_cfg *cfg = pick_div (tc, &c);
  sky1_draw_regs (tc);

  unsigned long parent = (unsigned long) hegel_draw_u64 (tc, 1000, 4000000000ULL);
  unsigned long target = (unsigned long) hegel_draw_u64 (tc, 1000, 4000000000ULL);
  char note[160];
  snprintf (note, sizeof note, "%s: parent %lu target %lu", cfg->name, parent, target);
  hegel_note (tc, note);

  unsigned int maxdiv = 1u << ((1u << cfg->div_cfg->width) - 1);
  unsigned long model = ceil_div (parent, maxdiv);
  for (unsigned int d = maxdiv; d >= 1; d >>= 1)
    if (ceil_div (parent, d) <= target)
      model = ceil_div (parent, d);

  struct clk_rate_request req = {
    .rate = target, .min_rate = 0, .max_rate = ULONG_MAX,
    .best_parent_rate = parent, .best_parent_hw = NULL,
  };
  int r = c->rate_ops->determine_rate (c->rate_hw, &req);
  HEGEL_ASSERT (r == 0, "%s: determine_rate returned %d", cfg->name, r);
  HEGEL_ASSERT (req.best_parent_rate == parent, "%s: parent rate changed to %lu",
                cfg->name, req.best_parent_rate);
  HEGEL_ASSERT (req.rate == model, "%s: determine_rate gave %lu, best achievable is %lu",
                cfg->name, req.rate, model);

  unsigned int off = (unsigned int) cfg->div_cfg->offset;
  u32 field = (u32) (clk_div_mask (cfg->div_cfg->width) << cfg->div_cfg->shift);
  u32 before = g_mmio[off / 4];
  r = c->rate_ops->set_rate (c->rate_hw, req.rate, parent);
  HEGEL_ASSERT (r == 0, "%s: set_rate(%lu, %lu) of a determined rate returned %d",
                cfg->name, req.rate, parent, r);
  u32 after = g_mmio[off / 4];
  HEGEL_ASSERT ((before & ~field) == (after & ~field),
                "%s: set_rate changed bits outside its field: 0x%08x -> 0x%08x",
                cfg->name, before, after);
  unsigned long now = c->rate_ops->recalc_rate (c->rate_hw, parent);
  HEGEL_ASSERT (now == req.rate, "%s: recalc after set_rate gives %lu, determined %lu",
                cfg->name, now, req.rate);
}

static void test_set_arbitrary (hegel_testcase *tc)
{
  sky1_world_reset ();
  sky1_probe_ok ();
  struct hshim_composite *c;
  const struct composite_clk_cfg *cfg = pick_div (tc, &c);
  sky1_draw_regs (tc);

  unsigned long parent = (unsigned long) hegel_draw_u64 (tc, 1000, 4000000000ULL);
  unsigned long rate = (unsigned long) hegel_draw_u64 (tc, 1000, 4000000000ULL);
  unsigned int off = (unsigned int) cfg->div_cfg->offset;
  u32 before = g_mmio[off / 4];
  int r = c->rate_ops->set_rate (c->rate_hw, rate, parent);
  if (r < 0) {
    HEGEL_ASSERT (g_mmio[off / 4] == before, "%s: failed set_rate (%d) still wrote 0x%08x -> 0x%08x",
                  cfg->name, r, before, g_mmio[off / 4]);
    return;
  }
  unsigned int maxdiv = 1u << ((1u << cfg->div_cfg->width) - 1);
  unsigned long now = c->rate_ops->recalc_rate (c->rate_hw, parent);
  if (ceil_div (parent, maxdiv) <= rate)
    HEGEL_ASSERT (now <= rate, "%s: set_rate(%lu, parent %lu) programmed %lu, faster than asked",
                  cfg->name, rate, parent, now);
  else
    HEGEL_ASSERT (now == ceil_div (parent, maxdiv),
                  "%s: request below parent/%u should clamp to /%u, got %lu",
                  cfg->name, maxdiv, maxdiv, now);
}

int main (void)
{
  hegel_run_test_n (test_determine_set_recalc, 1000);
  hegel_run_test_n (test_set_arbitrary, 1000);
  return 0;
}
