/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* i.MX7ULP / 8ULP PFD (drivers/clk/imx/clk-pfdv2.c): enable / disable /
** is_enabled / recalc_rate on the register model, over a drawn sequence.
**
** For PFD index i the gate bit is 8i+7 and the valid bit 8i+6 (from the
** constructor).  Properties (model):
**  - disable sets the gate bit, enable clears it; neither changes any bit
**    but the gate;
**  - enable returns 0 when the PFD reports valid, -ETIMEDOUT when it
**    never does;
**  - is_enabled is "gate bit clear";
**  - recalc_rate returns 0 for a zero frac and parent * 18 / frac
**    otherwise; set_rate(0) is -EINVAL and writes nothing;
**  - the other three PFDs' bytes are never touched. */
#include "hegel_c.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "drivers/clk/imx/clk-pfdv2.c"
#include "tpfd_model.h"

static void test_pfdv2_gate (hegel_testcase * tc)
{
  char buf[160];
  int idx = hegel_draw_int (tc, 0, 3);
  uint32_t v0 = (uint32_t) hegel_draw_u64 (tc, 0, 0xffffffffULL);
  int settles = hegel_draw_int (tc, 0, 1);
  unsigned long parent = tpfd_draw_parent (tc);
  int gate_bit = (idx + 1) * 8 - 1, vld_bit = gate_bit - 1;
  uint32_t gate = 1u << gate_bit, mine = 0xffu << (8 * idx);
  snprintf (buf, sizeof buf, "idx %d reg 0x%08x %s", idx, v0, settles ? "settles" : "never valid");
  hegel_note (tc, buf);
  tpfd_reset_model (v0, vld_bit, settles);
  shim_nclks = 0;
  shim_clk_register_ret = 0;
  struct clk_hw * hw = imx_clk_hw_pfdv2 (IMX_PFDV2_IMX8ULP, "pfd", "pll",
                                         (void __iomem *) TPFD_BASE, (u8) idx);
  HEGEL_ASSERT (hw && !IS_ERR (hw), "registration failed");
  const struct clk_ops * ops = shim_clk_find (hw)->ops;
  uint32_t others = FM.v & ~mine;

  hegel_collection c = hegel_collection_new (tc, 0, 20);
  while (hegel_collection_more (tc, c)) {
    int op = hegel_draw_int (tc, 0, 4);
    uint32_t before = FM.v;
    if (op == 0) {
      hegel_note (tc, "disable");
      ops->disable (hw);
      HEGEL_ASSERT (FM.v == (before | gate), "disable: 0x%08x -> 0x%08x", before, FM.v);
    } else if (op == 1) {
      hegel_note (tc, "enable");
      int r = ops->enable (hw);
      HEGEL_ASSERT (FM.v == (before & ~gate), "enable: 0x%08x -> 0x%08x", before, FM.v);
      HEGEL_ASSERT (r == (settles ? 0 : -ETIMEDOUT), "enable returned %d (settles %d)", r,
                    settles);
    } else if (op == 2) {
      int e = ops->is_enabled (hw);
      HEGEL_ASSERT (e == !(FM.v & gate), "is_enabled %d with reg 0x%08x", e, FM.v);
    } else if (op == 3) {
      unsigned f = (FM.v >> (8 * idx)) & 0x3f;
      unsigned long r = ops->recalc_rate (hw, parent);
      uint64_t want = f ? tpfd_out (parent, f) : 0;
      HEGEL_ASSERT (r == want, "recalc_rate %lu, frac %u gives %llu", r, f,
                    (unsigned long long) want);
    } else {
      unsigned nw = FM.nwrites;
      int r = ops->set_rate (hw, 0, parent);
      HEGEL_ASSERT (r == -EINVAL && FM.nwrites == nw, "set_rate(0): ret %d, %u writes", r,
                    FM.nwrites - nw);
    }
    HEGEL_ASSERT ((FM.v & ~mine) == others, "another PFD's byte changed: 0x%08x", FM.v);
    HEGEL_ASSERT (!FM.bad, "access outside the PFD register");
  }
  hegel_collection_free (tc, c);
  free (to_clk_pfdv2 (hw));
}

int main (void)
{
  hegel_run_test_n (test_pfdv2_gate, 500);
  return 0;
}
