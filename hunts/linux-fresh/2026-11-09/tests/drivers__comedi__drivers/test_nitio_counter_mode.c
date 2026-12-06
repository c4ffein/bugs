/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (ni_tio.c, ni_tio_set_counter_mode through
** INSN_CONFIG_SET_COUNTER_MODE): for any 32-bit mode word whose reload
** source is not "gate select" (the one mode documented to change gating),
**   - the call succeeds;
**   - the register bits follow the NI_GPCT_* mode word documented in
**     include/uapi/linux/comedi.h: the bits that "map directly on to the
**     mode register", the reload-source-switching bit, the counting
**     direction in the command register, OR-gate and output-invert in the
**     input-select register, and (m series / 660x) counting mode, index
**     phase and index enable in the counting-mode register;
**   - it leaves the clock source, its period, and both gates as configured
**     before (a frame property: a mode change is not a source change). */
#include "drivers/comedi/drivers/ni_tio.c"
#include "nitio_fake.h"

#define DIRECT_MASK (NI_GPCT_GATE_ON_BOTH_EDGES_BIT | NI_GPCT_EDGE_GATE_MODE_MASK | \
                     NI_GPCT_STOP_MODE_MASK | NI_GPCT_OUTPUT_MODE_MASK | \
                     NI_GPCT_HARDWARE_DISARM_MASK | NI_GPCT_LOADING_ON_TC_BIT | \
                     NI_GPCT_LOADING_ON_GATE_BIT | NI_GPCT_LOAD_B_SELECT_BIT)

static void test_counter_mode (hegel_testcase *tc)
{
  enum ni_gpct_variant v;
  struct ni_gpct_device *d = nf_draw_device (tc, 0, 2, &v);
  struct ni_gpct *c = nf_draw_counter (tc, d);
  unsigned int cidx = c->counter_index;
  unsigned int list[48], n;
  unsigned int clk = nf_draw_clock (tc, v);
  unsigned int period = (unsigned int)hegel_draw_int (tc, 0, 1000000);
  unsigned int g0, g1 = 0, mode, r;
  unsigned int clk_b, per_b, g0_b, g1_b = 0, clk_a, per_a, g0_a, g1_a = 0;
  bool two = v != ni_gpct_variant_e_series;
  char buf[160];
  int ret;

  n = nf_gate0_list (v, list);
  g0 = list[hegel_draw_int (tc, 0, (int)n - 1)] | (hegel_draw_bool (tc) ? CR_INVERT : 0u)
       | (hegel_draw_bool (tc) ? CR_EDGE : 0u);
  if (two) {
    n = nf_gate1_list (v, list);
    g1 = list[hegel_draw_int (tc, 0, (int)n - 1)] | (hegel_draw_bool (tc) ? CR_INVERT : 0u);
  }
  mode = (unsigned int)hegel_draw_u64 (tc, 0, UINT32_MAX);
  if ((mode & NI_GPCT_RELOAD_SOURCE_MASK) == NI_GPCT_RELOAD_SOURCE_GATE_SELECT_BITS)
    mode &= ~(unsigned int)NI_GPCT_RELOAD_SOURCE_MASK;

  snprintf (buf, sizeof buf, "clock 0x%08x/%u ns gate0 0x%08x gate1 0x%08x mode 0x%08x",
            clk, period, g0, g1, mode);
  hegel_note (tc, buf);

  HEGEL_ASSERT (nf_set_clock (c, clk, period) == 0, "SET_CLOCK_SRC failed");
  HEGEL_ASSERT (nf_set_gate (c, 0, g0) == 0, "SET_GATE_SRC 0 failed");
  if (two)
    HEGEL_ASSERT (nf_set_gate (c, 1, g1) == 0, "SET_GATE_SRC 1 failed");
  HEGEL_ASSERT (nf_get_clock (c, &clk_b, &per_b) == 0, "GET_CLOCK_SRC failed");
  HEGEL_ASSERT (nf_get_gate (c, 0, &g0_b) == 0, "GET_GATE_SRC 0 failed");
  if (two)
    HEGEL_ASSERT (nf_get_gate (c, 1, &g1_b) == 0, "GET_GATE_SRC 1 failed");

  ret = nf_set_mode (c, mode);
  HEGEL_ASSERT (ret == 0, "SET_COUNTER_MODE 0x%08x failed: %d", mode, ret);

  /* register model */
  r = nf_soft (c, NITIO_MODE_REG (cidx));
  HEGEL_ASSERT ((r & DIRECT_MASK) == (mode & DIRECT_MASK),
                "mode register direct bits 0x%04x, expected 0x%04x", r & DIRECT_MASK,
                mode & DIRECT_MASK);
  HEGEL_ASSERT (!!(r & GI_RELOAD_SRC_SWITCHING) ==
                ((mode & NI_GPCT_RELOAD_SOURCE_MASK) == NI_GPCT_RELOAD_SOURCE_SWITCHING_BITS),
                "reload-source-switching bit wrong for mode 0x%08x", mode);
  r = nf_soft (c, NITIO_CMD_REG (cidx));
  HEGEL_ASSERT ((r & GI_CNT_DIR_MASK) == GI_CNT_DIR (mode >> NI_GPCT_COUNTING_DIRECTION_SHIFT),
                "counting direction bits 0x%x for mode 0x%08x", r & GI_CNT_DIR_MASK, mode);
  r = nf_soft (c, NITIO_INPUT_SEL_REG (cidx));
  HEGEL_ASSERT (!!(r & GI_OR_GATE) == !!(mode & NI_GPCT_OR_GATE_BIT), "OR-gate bit wrong");
  HEGEL_ASSERT (!!(r & GI_OUTPUT_POL_INVERT) == !!(mode & NI_GPCT_INVERT_OUTPUT_BIT),
                "output-invert bit wrong");
  if (two) {
    r = nf_soft (c, NITIO_CNT_MODE_REG (cidx));
    HEGEL_ASSERT ((r & GI_CNT_MODE_MASK) == ((mode >> NI_GPCT_COUNTING_MODE_SHIFT) & 7),
                  "counting mode bits %u for mode 0x%08x", r & GI_CNT_MODE_MASK, mode);
    HEGEL_ASSERT ((r & GI_INDEX_PHASE_MASK) == GI_INDEX_PHASE (mode >> NI_GPCT_INDEX_PHASE_BITSHIFT),
                  "index phase bits wrong for mode 0x%08x", mode);
    HEGEL_ASSERT (!!(r & GI_INDEX_MODE) == !!(mode & NI_GPCT_INDEX_ENABLE_BIT),
                  "index enable bit wrong for mode 0x%08x", mode);
  }

  /* frame: sources unchanged */
  HEGEL_ASSERT (nf_get_clock (c, &clk_a, &per_a) == 0, "GET_CLOCK_SRC failed after mode");
  HEGEL_ASSERT (clk_a == clk_b && per_a == per_b,
                "SET_COUNTER_MODE 0x%08x changed the clock: 0x%08x/%u -> 0x%08x/%u",
                mode, clk_b, per_b, clk_a, per_a);
  HEGEL_ASSERT (nf_get_gate (c, 0, &g0_a) == 0, "GET_GATE_SRC 0 failed after mode");
  HEGEL_ASSERT (g0_a == g0_b, "SET_COUNTER_MODE 0x%08x changed gate 0: 0x%08x -> 0x%08x",
                mode, g0_b, g0_a);
  if (two) {
    HEGEL_ASSERT (nf_get_gate (c, 1, &g1_a) == 0, "GET_GATE_SRC 1 failed after mode");
    HEGEL_ASSERT (g1_a == g1_b, "SET_COUNTER_MODE 0x%08x changed gate 1: 0x%08x -> 0x%08x",
                  mode, g1_b, g1_a);
  }
  ni_gpct_device_destroy (d);
}

int main (void)
{
  hegel_run_test_n (test_counter_mode, 1000);
  return 0;
}
