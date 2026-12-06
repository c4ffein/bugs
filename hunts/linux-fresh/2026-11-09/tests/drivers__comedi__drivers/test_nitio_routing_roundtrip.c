/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (ni_tio.c, ni_tio_set_routing / ni_tio_get_routing, the
** device-global routing interface ni_mio_common.c and ni_660x.c use for
** counter gate / aux / A / B / Z destinations): for an existing counter,
** after a successful ni_tio_set_routing(dest, reg), ni_tio_get_routing(dest)
**   - is non-negative (its contract: "the register value of the destination
**     output selector; -EINVAL if terminal is not configured for output";
**     callers treat a negative value as "not connected"), and
**   - equals what was set: reg for the gate (selector bits plus CR_INVERT /
**     CR_EDGE, which connect_route() passes through from the user's src),
**     selector | CR_INVERT for the aux (second) gate, and the 5-bit
**     selector (clamped to 0x1f) for A/B/Z.
** Reading ni_tio_get_gate_src_raw: an inverted gate puts CR_INVERT
** (0x80000000) in the returned int, which makes it negative: expected red. */
#include "drivers/comedi/drivers/ni_tio.c"
#include "nitio_fake.h"

enum { K_GATE, K_AUX, K_A, K_B, K_Z };

static void test_routing_roundtrip (hegel_testcase *tc)
{
  enum ni_gpct_variant v;
  struct ni_gpct_device *d = nf_draw_device (tc, 0, 2, &v);
  unsigned int idx = (unsigned int)hegel_draw_int (tc, 0, (int)d->num_counters - 1);
  int kmax = v == ni_gpct_variant_e_series ? K_GATE
           : v == ni_gpct_variant_660x ? K_AUX : K_Z;
  int kind = hegel_draw_int (tc, K_GATE, kmax);
  unsigned int dest, reg, expected;
  char buf[160];
  int ret;

  switch (kind) {
  case K_GATE: dest = NI_CtrGate (idx); break;
  case K_AUX:  dest = NI_CtrAux (idx); break;
  case K_A:    dest = NI_CtrA (idx); break;
  case K_B:    dest = NI_CtrB (idx); break;
  default:     dest = NI_CtrZ (idx); break;
  }
  if (kind == K_GATE || kind == K_AUX) {
    reg = (unsigned int)hegel_draw_int (tc, 0, 0x1f);
    if (hegel_draw_bool (tc))
      reg |= CR_INVERT;
    if (hegel_draw_bool (tc))
      reg |= CR_EDGE;
    expected = kind == K_GATE ? reg : (CR_CHAN (reg) | (reg & CR_INVERT));
  } else {
    reg = (unsigned int)hegel_draw_int (tc, 0, 0x3f);
    expected = reg > 0x1f ? 0x1f : reg;
  }
  snprintf (buf, sizeof buf, "counter %u kind %d dest 0x%x reg 0x%08x", idx, kind, dest, reg);
  hegel_note (tc, buf);

  ret = ni_tio_set_routing (d, dest, reg);
  HEGEL_ASSERT (ret == 0, "ni_tio_set_routing(0x%x, 0x%08x) failed: %d", dest, reg, ret);
  ret = ni_tio_get_routing (d, dest);
  HEGEL_ASSERT (ret >= 0, "ni_tio_get_routing(0x%x) = %d (0x%08x) after setting 0x%08x: "
                "a configured destination reads back as an error",
                dest, ret, (unsigned int)ret, reg);
  HEGEL_ASSERT ((unsigned int)ret == expected,
                "routing round trip dest 0x%x: set 0x%08x, got 0x%08x, expected 0x%08x",
                dest, reg, (unsigned int)ret, expected);
  ni_gpct_device_destroy (d);
}

int main (void)
{
  hegel_run_test_n (test_routing_roundtrip, 1000);
  return 0;
}
