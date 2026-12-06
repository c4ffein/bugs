/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* i.MX6 PFD (drivers/clk/imx/clk-pfd.c): determine_rate, set_rate,
** recalc_rate, for targets >= parent * 18 / 255.
**
** Output = parent * 18 / frac with frac in 12..35.  Properties, for a drawn
** parent, PFD index 0..3, register contents and target:
**  - determine_rate returns 0 and parent * 18 / f with f =
**    clamp(round(parent * 18 / target), 12, 35);
**  - set_rate(that rate) programs f into the index's 6-bit field through
**    the CLR then SET aliases, leaving every other bit of the register
**    (the other three PFDs, gate bits) unchanged;
**  - recalc_rate then gives the determined rate back;
**  - enable / disable clear / set only the index's gate bit (bit
**    8 * idx + 7), and is_enabled is "gate bit clear". */
#include "hegel_c.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "drivers/clk/imx/clk-pfd.c"
#include "tpfd_model.h"

static void test_pfd_rate (hegel_testcase * tc)
{
  char buf[200];
  unsigned long parent = tpfd_draw_parent (tc);
  int idx = hegel_draw_int (tc, 0, 3);
  uint32_t v0 = (uint32_t) hegel_draw_u64 (tc, 0, 0xffffffffULL);
  uint64_t lo = (uint64_t) parent * 18 / 255 + 1;
  unsigned long target = (unsigned long) hegel_draw_u64 (tc, lo, (uint64_t) parent * 3);
  snprintf (buf, sizeof buf, "parent %lu idx %d reg 0x%08x target %lu", parent, idx, v0, target);
  hegel_note (tc, buf);

  tpfd_reset_model (v0, -1, 0);
  shim_nclks = 0;
  shim_clk_register_ret = 0;
  struct clk_hw * hw = imx_clk_hw_pfd ("pfd", "pll2_bus", (void __iomem *) TPFD_BASE, (u8) idx);
  HEGEL_ASSERT (hw && !IS_ERR (hw), "registration failed");
  struct shim_clk_rec * rec = shim_clk_find (hw);
  const struct clk_ops * ops = rec->ops;

  struct clk_rate_request req;
  memset (&req, 0, sizeof req);
  req.rate = target;
  req.best_parent_rate = parent;
  int r = ops->determine_rate (hw, &req);
  unsigned f = tpfd_frac_for (parent, target);
  uint64_t want = tpfd_out (parent, f);
  snprintf (buf, sizeof buf, "determine_rate -> %lu (expected frac %u: %llu)", req.rate, f,
            (unsigned long long) want);
  hegel_note (tc, buf);
  HEGEL_ASSERT (r == 0 && req.rate == want, "determine_rate(%lu) -> %lu, expected %llu",
                target, req.rate, (unsigned long long) want);

  uint32_t field = 0x3fu << (8 * idx);
  uint32_t before = FM.v;
  r = ops->set_rate (hw, req.rate, parent);
  HEGEL_ASSERT (r == 0, "set_rate returned %d", r);
  HEGEL_ASSERT (!FM.bad, "access outside the PFD register");
  HEGEL_ASSERT ((FM.v & ~field) == (before & ~field), "set_rate changed bits outside the field: "
                "0x%08x -> 0x%08x", before, FM.v);
  unsigned got_f = (FM.v >> (8 * idx)) & 0x3f;
  HEGEL_ASSERT (got_f == f, "set_rate(%lu) programmed frac %u, expected %u", req.rate, got_f, f);
  unsigned long back = ops->recalc_rate (hw, parent);
  HEGEL_ASSERT (back == req.rate, "recalc_rate %lu after set_rate(%lu)", back, req.rate);

  uint32_t gate = 1u << (8 * idx + 7);
  before = FM.v;
  ops->disable (hw);
  HEGEL_ASSERT (FM.v == (before | gate), "disable: 0x%08x -> 0x%08x", before, FM.v);
  HEGEL_ASSERT (ops->is_enabled (hw) == 0, "disabled but is_enabled");
  before = FM.v;
  r = ops->enable (hw);
  HEGEL_ASSERT (r == 0 && FM.v == (before & ~gate), "enable: 0x%08x -> 0x%08x (ret %d)", before,
                FM.v, r);
  HEGEL_ASSERT (ops->is_enabled (hw) == 1, "enabled but is_enabled says no");
  free (to_clk_pfd (hw));
}

int main (void)
{
  hegel_run_test_n (test_pfd_rate, 1000);
  return 0;
}
