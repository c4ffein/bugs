/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (ni_tio.c, INSN_CONFIG_SET_GATE_SRC / GET_GATE_SRC): for every
** variant, counter and gate (0, and 1 where the variant has a second
** gate), and every gate selection the variant documents:
**   - SET succeeds and GET succeeds;
**   - an enabled first gate reads back as exactly selection | CR_INVERT |
**     CR_EDGE as given;
**   - an enabled second gate reads back as selection | CR_INVERT as given
**     (the second gate has no edge mode);
**   - a disabled gate (NI_GPCT_DISABLED_GATE_SELECT) still reads back its
**     selection, with the disabled flag set;
**   - setting the other gate does not change this one. */
#include "drivers/comedi/drivers/ni_tio.c"
#include "nitio_fake.h"

static unsigned int draw_gate_src (hegel_testcase *tc, enum ni_gpct_variant v,
                                   unsigned int gate, bool *disabled)
{
  unsigned int list[48];
  unsigned int n = gate ? nf_gate1_list (v, list) : nf_gate0_list (v, list);
  unsigned int src = list[hegel_draw_int (tc, 0, (int)n - 1)];

  if (hegel_draw_bool (tc))
    src |= CR_INVERT;
  if (hegel_draw_bool (tc))
    src |= CR_EDGE;
  *disabled = hegel_draw_int (tc, 0, 3) == 0;
  if (*disabled)
    src |= NI_GPCT_DISABLED_GATE_SELECT;
  return src;
}

static void check_gate (struct ni_gpct *c, unsigned int gate, unsigned int src, bool disabled)
{
  unsigned int chan = CR_CHAN (src) & ~NI_GPCT_DISABLED_GATE_SELECT;
  unsigned int got = 0;
  int ret = nf_get_gate (c, gate, &got);

  HEGEL_ASSERT (ret == 0, "GET_GATE_SRC gate %u failed: %d (set 0x%08x)", gate, ret, src);
  if (disabled) {
    HEGEL_ASSERT (CR_CHAN (got) == (chan | NI_GPCT_DISABLED_GATE_SELECT),
                  "disabled gate %u: set 0x%08x, got 0x%08x", gate, src, got);
  } else if (gate == 0) {
    HEGEL_ASSERT (got == (chan | (src & (CR_INVERT | CR_EDGE))),
                  "gate 0 round trip: set 0x%08x, got 0x%08x", src, got);
  } else {
    HEGEL_ASSERT (got == (chan | (src & CR_INVERT)),
                  "gate 1 round trip: set 0x%08x, got 0x%08x", src, got);
  }
}

static void test_gate_roundtrip (hegel_testcase *tc)
{
  enum ni_gpct_variant v;
  struct ni_gpct_device *d = nf_draw_device (tc, 0, 2, &v);
  struct ni_gpct *c = nf_draw_counter (tc, d);
  bool two = v != ni_gpct_variant_e_series;
  unsigned int gate = two ? (unsigned int)hegel_draw_int (tc, 0, 1) : 0;
  bool dis, dis2;
  unsigned int src = draw_gate_src (tc, v, gate, &dis), src2;
  char buf[128];
  int ret;

  snprintf (buf, sizeof buf, "set gate %u to 0x%08x", gate, src);
  hegel_note (tc, buf);
  ret = nf_set_gate (c, gate, src);
  HEGEL_ASSERT (ret == 0, "SET_GATE_SRC gate %u 0x%08x failed: %d", gate, src, ret);
  check_gate (c, gate, src, dis);

  if (two) {
    src2 = draw_gate_src (tc, v, 1 - gate, &dis2);
    snprintf (buf, sizeof buf, "then gate %u to 0x%08x", 1 - gate, src2);
    hegel_note (tc, buf);
    ret = nf_set_gate (c, 1 - gate, src2);
    HEGEL_ASSERT (ret == 0, "SET_GATE_SRC gate %u 0x%08x failed: %d", 1 - gate, src2, ret);
    check_gate (c, 1 - gate, src2, dis2);
    check_gate (c, gate, src, dis);
  }
  HEGEL_ASSERT (nf.bad_access == 0, "register access outside the device's chips");
  ni_gpct_device_destroy (d);
}

int main (void)
{
  hegel_run_test_n (test_gate_roundtrip, 1000);
  return 0;
}
