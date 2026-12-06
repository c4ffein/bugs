/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* i.MX7ULP / 8ULP PFD (drivers/clk/imx/clk-pfdv2.c): determine_rate,
** set_rate, recalc_rate, for targets >= 528 MHz * 18 / 255.
**
** determine_rate tries three parent rates (480 MHz, 528 MHz and the
** current parent rate), each with frac = clamp(round(parent * 18 /
** target), 12, 35).  Properties:
**  - it returns 0, a best_parent_rate among the three, and rate = that
**    parent * 18 / its frac;
**  - no other of the three candidates (computed here, without truncation)
**    is strictly closer to the target;
**  - set_rate(rate, best parent) returns 0, gates the PFD if it was running
**    (the code's comment: the PFD cannot change rate ungated), programs the
**    frac field and leaves every other bit except the gate as it was;
**  - recalc_rate(best parent) gives the determined rate back. */
#include "hegel_c.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "drivers/clk/imx/clk-pfdv2.c"
#include "tpfd_model.h"

static void test_pfdv2_rate (hegel_testcase * tc)
{
  char buf[200];
  unsigned long cur = tpfd_draw_parent (tc);
  int idx = hegel_draw_int (tc, 0, 3);
  uint32_t v0 = (uint32_t) hegel_draw_u64 (tc, 0, 0xffffffffULL);
  uint64_t lo = 528000000ull * 18 / 255 + 1;
  if ((uint64_t) cur * 18 / 255 + 1 > lo)
    lo = (uint64_t) cur * 18 / 255 + 1;
  unsigned long target = (unsigned long) hegel_draw_u64 (tc, lo, 3000000000ull);
  int type = hegel_draw_int (tc, 0, 1);
  snprintf (buf, sizeof buf, "parent %lu idx %d reg 0x%08x target %lu", cur, idx, v0, target);
  hegel_note (tc, buf);

  int gate_bit = (idx + 1) * 8 - 1, vld_bit = gate_bit - 1;
  tpfd_reset_model (v0, vld_bit, 1);
  shim_nclks = 0;
  shim_clk_register_ret = 0;
  struct clk_hw * hw = imx_clk_hw_pfdv2 (type ? IMX_PFDV2_IMX8ULP : IMX_PFDV2_IMX7ULP, "pfd",
                                         "pll", (void __iomem *) TPFD_BASE, (u8) idx);
  HEGEL_ASSERT (hw && !IS_ERR (hw), "registration failed");
  struct shim_clk_rec * rec = shim_clk_find (hw);
  const struct clk_ops * ops = rec->ops;
  HEGEL_ASSERT ((rec->flags & CLK_SET_RATE_GATE)
                && (!!(rec->flags & CLK_SET_RATE_PARENT) == (type == 0)),
                "registration flags 0x%lx for type %d", rec->flags, type);

  struct clk_rate_request req;
  memset (&req, 0, sizeof req);
  req.rate = target;
  req.best_parent_rate = cur;
  int r = ops->determine_rate (hw, &req);
  snprintf (buf, sizeof buf, "determine_rate -> %lu from parent %lu", req.rate,
            req.best_parent_rate);
  hegel_note (tc, buf);
  HEGEL_ASSERT (r == 0, "determine_rate returned %d", r);
  unsigned long parents[3] = { 480000000UL, 528000000UL, cur };
  int pi, found = 0;
  for (pi = 0; pi < 3; pi++) {
    unsigned f = tpfd_frac_for (parents[pi], target);
    uint64_t cand = tpfd_out (parents[pi], f);
    uint64_t dc = cand > target ? cand - target : target - cand;
    uint64_t dg = req.rate > target ? req.rate - target : target - req.rate;
    HEGEL_ASSERT (dc >= dg, "parent %lu frac %u gives %llu, closer to %lu than %lu", parents[pi],
                  f, (unsigned long long) cand, target, req.rate);
    if (req.best_parent_rate == parents[pi] && req.rate == cand)
      found = 1;
  }
  HEGEL_ASSERT (found, "determine_rate -> %lu from parent %lu: not that parent's candidate",
                req.rate, req.best_parent_rate);

  uint32_t field = 0x3fu << (8 * idx), gate = 1u << gate_bit, vld = 1u << vld_bit;
  uint32_t before = FM.v;
  r = ops->set_rate (hw, req.rate, req.best_parent_rate);
  HEGEL_ASSERT (r == 0, "set_rate returned %d", r);
  HEGEL_ASSERT (!FM.bad, "access outside the PFD register");
  HEGEL_ASSERT (FM.v & gate, "set_rate left the PFD ungated (0x%08x)", FM.v);
  HEGEL_ASSERT ((FM.v & ~(field | gate | vld)) == (before & ~(field | gate | vld)),
                "set_rate changed other bits: 0x%08x -> 0x%08x", before, FM.v);
  unsigned long back = ops->recalc_rate (hw, req.best_parent_rate);
  HEGEL_ASSERT (back == req.rate, "recalc_rate %lu after set_rate(%lu)", back, req.rate);
  free (to_clk_pfdv2 (hw));
}

int main (void)
{
  hegel_run_test_n (test_pfdv2_rate, 1000);
  return 0;
}
