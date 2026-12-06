/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Model test of the pinmux side: random sequences of set_mux on generic
** groups (1..8 registered pins, any function name, as the DT parser builds
** them) and gpio_request_enable on any pin 0..63, against a model:
**   - set_mux succeeds iff exactly one route of the group's function covers
**     every pin of the group (ur_find_group_route's documented contract) and
**     every pin's port supports that route's mode; it then sets each pin's
**     FUNC_0/FUNC_1 bits to the route's mode and nothing else;
**   - gpio_request_enable succeeds iff the pin is registered, its port
**     supports GPIO and the "gpio" route covers it; it then clears that
**     pin's mode bits;
**   - the conf registers never change, the lock is never left held.
** The model reuses the DP1000 route and port tables as data only. */
#include "ur_harness.h"

static u32 model[UR_MMIO_BYTES / 4];

static int model_route (const char *fn, u64 mask, u32 *mode)
{
  int hits = 0;
  for (size_t i = 0; i < ARRAY_SIZE (ur_dp1000_routes); i++) {
    const struct ur_func_route *r = &ur_dp1000_routes[i];
    if (!strcmp (r->function, fn) && (r->valid_pins & mask) == mask) {
      hits++;
      *mode = r->mode;
    }
  }
  return hits == 1 ? 0 : -EINVAL;
}

static int model_set_mux (const unsigned int *pins, unsigned int np, const char *fn)
{
  u64 mask = 0;
  u32 mode = 0;
  for (unsigned int i = 0; i < np; i++)
    mask |= 1ULL << pins[i];
  if (!np || model_route (fn, mask, &mode))
    return -EINVAL;
  for (unsigned int i = 0; i < np; i++) {
    const struct ur_port_desc *pd = &ur_dp1000_ports[ur_port_of (pins[i])];
    if (mode != UR_FUNC_DEFAULT && !(pd->supported_modes & mode))
      return -EINVAL;
    ur_set_mux_bits (model, pins[i], mode);
  }
  return 0;
}

static int model_gpio (unsigned int pin)
{
  u32 mode = 0;
  if (pin >= UR_NPINS || !ur_dp1000_ports[ur_port_of (pin)].supports_gpio)
    return -EINVAL;
  if (model_route ("gpio", 1ULL << pin, &mode))
    return -EINVAL;
  ur_set_mux_bits (model, pin, mode);
  return 0;
}

/* Pins near the routes' boundaries are the interesting ones: draw from a
** route's own pin set half of the time. */
static unsigned int draw_group_pin (hegel_testcase *tc, int route_bias)
{
  if (route_bias >= 0) {
    u64 m = ur_dp1000_routes[route_bias].valid_pins;
    int lo = __builtin_ctzll (m), hi = 63 - __builtin_clzll (m);
    if (hegel_draw_int (tc, 0, 1))
      return (unsigned int) hegel_draw_int (tc, lo > 0 ? lo - 1 : 0,
                                            hi + 1 < (int) UR_NPINS ? hi + 1 : hi);
  }
  return (unsigned int) hegel_draw_int (tc, 0, UR_NPINS - 1);
}

static void test_mux_model (hegel_testcase *tc)
{
  ur_setup (tc, true);
  memcpy (model, ur_mmio, sizeof model);
  char msg[200];
  int nops = hegel_draw_int (tc, 1, 25);
  hegel_start_span (tc, HEGEL_SPAN_LIST);
  for (int step = 0; step < nops; step++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    if (hegel_draw_int (tc, 0, 3)) {
      int rb = hegel_draw_int (tc, -1, (int) ARRAY_SIZE (ur_dp1000_routes) - 1);
      const char *fn = rb >= 0 && hegel_draw_int (tc, 0, 3)
                       ? ur_dp1000_routes[rb].function
                       : ur_func_names[hegel_draw_int (tc, 0, UR_NFUNC_NAMES - 1)];
      unsigned int np = (unsigned int) hegel_draw_int (tc, 1, 8);
      unsigned int pins[8];
      for (unsigned int i = 0; i < np; i++)
        pins[i] = draw_group_pin (tc, rb);
      unsigned int sel = ur_add_group (pins, np, fn);
      snprintf (msg, sizeof msg, "step %d: set_mux \"%s\" grp%u: %u pins, first %u last %u",
                step, fn, sel, np, pins[0], pins[np - 1]);
      hegel_note (tc, msg);
      int exp = model_set_mux (pins, np, fn);
      int got = ur_pinmux_ops.set_mux (ur_pctldev, ur_pctldev->num_functions - 1, sel);
      HEGEL_ASSERT (got == exp, "step %d: set_mux(\"%s\", %u pins) = %d, model %d", step, fn, np,
                    got, exp);
    } else {
      unsigned int pin = (unsigned int) hegel_draw_int (tc, 0, 63);
      snprintf (msg, sizeof msg, "step %d: gpio_request_enable(%u)", step, pin);
      hegel_note (tc, msg);
      int exp = model_gpio (pin);
      int got = ur_pinmux_ops.gpio_request_enable (ur_pctldev, NULL, pin);
      HEGEL_ASSERT (got == exp, "step %d: gpio_request_enable(%u) = %d, model %d", step, pin,
                    got, exp);
    }
    if (memcmp (ur_mmio, model, sizeof model)) {
      ur_dump_diff (tc, model);
      HEGEL_ASSERT (0, "register file diverged from the model after step %d", step);
    }
    HEGEL_ASSERT (ur_lock_depth == 0, "lock left held after step %d", step);
    hegel_stop_span (tc, 0);
  }
  hegel_stop_span (tc, 0);
}

int main (void)
{
  hegel_run_test_n (test_mux_model, 1000);
  return 0;
}
