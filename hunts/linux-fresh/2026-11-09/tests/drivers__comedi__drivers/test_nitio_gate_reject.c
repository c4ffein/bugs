/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (ni_tio.c, ni_tio_set_gate_src through INSN_CONFIG_SET_GATE_SRC):
** a gate selection the variant does not support is rejected with -EINVAL
** AND leaves the counter's gate configuration as it was (a failed
** configuration call must not have side effects).
**
** Reading ni_tio_set_gate_src: step 1 disables the gate before step 2
** validates the selection, and the error return skips step 3, so a
** rejected selection leaves a previously working gate disabled.  Expected
** red (the -EINVAL itself is right; the side effect is what is checked). */
#include "drivers/comedi/drivers/ni_tio.c"
#include "nitio_fake.h"

static void test_gate_reject (hegel_testcase *tc)
{
  enum ni_gpct_variant v;
  struct ni_gpct_device *d = nf_draw_device (tc, 1, 2, &v);
  struct ni_gpct *c = nf_draw_counter (tc, d);
  unsigned int gate = v == ni_gpct_variant_660x ? (unsigned int)hegel_draw_int (tc, 0, 1) : 0;
  unsigned int list[48];
  unsigned int n = gate ? nf_gate1_list (v, list) : nf_gate0_list (v, list);
  unsigned int good = list[hegel_draw_int (tc, 0, (int)n - 1)];
  unsigned int bad, before = 0, after = 0;
  char buf[160];
  int ret;

  if (hegel_draw_bool (tc))
    good |= CR_INVERT;
  bad = (unsigned int)hegel_draw_int (tc, 0, 0x7fff);
  hegel_assume (tc, !nf_in_list (list, n, bad));
  if (hegel_draw_bool (tc))
    bad |= CR_EDGE;

  snprintf (buf, sizeof buf, "gate %u: good 0x%08x then unsupported 0x%08x", gate, good, bad);
  hegel_note (tc, buf);

  ret = nf_set_gate (c, gate, good);
  HEGEL_ASSERT (ret == 0, "SET_GATE_SRC 0x%08x failed: %d", good, ret);
  ret = nf_get_gate (c, gate, &before);
  HEGEL_ASSERT (ret == 0, "GET_GATE_SRC failed: %d", ret);

  ret = nf_set_gate (c, gate, bad);
  HEGEL_ASSERT (ret == -EINVAL, "unsupported gate selection 0x%08x accepted (ret %d)", bad, ret);
  ret = nf_get_gate (c, gate, &after);
  HEGEL_ASSERT (ret == 0, "GET_GATE_SRC failed after a rejected set: %d", ret);
  HEGEL_ASSERT (after == before,
                "rejected SET_GATE_SRC 0x%08x changed gate %u: 0x%08x -> 0x%08x",
                bad, gate, before, after);
  ni_gpct_device_destroy (d);
}

int main (void)
{
  hegel_run_test_n (test_gate_reject, 1000);
  return 0;
}
