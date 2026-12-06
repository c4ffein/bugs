/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Contract of ur_find_group_route (kernel-doc in pinctrl-ultrarisc.c):
** "finds the unique route whose valid_pins mask covers all pins in
** @group_mask ... If multiple routes match, the lookup fails. Return: 0 on
** success, or -EINVAL if no matching route exists or ... ambiguous".
** Checked for any function name (route names, unknown names, a prefix of
** a route name, the empty string) and any 64-bit mask built from route
** masks, single pins and arbitrary bits; on success *route_out is the one
** covering route, on failure it is not written.
**
** Second property, of the DP1000 tables: every pin a route lists is a
** registered pin whose port supports the route's mode, so a group the
** lookup accepts can never fail half-way through ur_set_mux; and for every
** function each single pin has at most one route (no singleton group is
** ambiguous). */
#include "ur_harness.h"

static const char *draw_function (hegel_testcase *tc)
{
  static const char *const extra[] = { "gpi", "gpioX", "I2C", "spi ", "lp" };
  int k = hegel_draw_int (tc, 0, 2);
  if (k == 0)
    return ur_dp1000_routes[hegel_draw_int (tc, 0, (int) ARRAY_SIZE (ur_dp1000_routes) - 1)]
           .function;
  if (k == 1)
    return ur_func_names[hegel_draw_int (tc, 0, UR_NFUNC_NAMES - 1)];
  return extra[hegel_draw_int (tc, 0, (int) ARRAY_SIZE (extra) - 1)];
}

static u64 draw_mask (hegel_testcase *tc)
{
  int k = hegel_draw_int (tc, 0, 3);
  u64 m = 0;
  if (k == 0) {                       /* a sub-mask of one route */
    u64 rm = ur_dp1000_routes[hegel_draw_int (tc, 0, (int) ARRAY_SIZE (ur_dp1000_routes) - 1)]
             .valid_pins;
    m = rm & hegel_draw_u64 (tc, 0, UINT64_MAX);
  } else if (k == 1) {                /* a few single pins */
    int n = hegel_draw_int (tc, 0, 4);
    for (int i = 0; i < n; i++)
      m |= 1ULL << hegel_draw_int (tc, 0, 63);
  } else if (k == 2) {                /* a route mask plus one stray pin */
    m = ur_dp1000_routes[hegel_draw_int (tc, 0, (int) ARRAY_SIZE (ur_dp1000_routes) - 1)]
        .valid_pins | (1ULL << hegel_draw_int (tc, 0, 63));
  } else {
    m = hegel_draw_u64 (tc, 0, UINT64_MAX);
  }
  return m;
}

static void test_route_lookup (hegel_testcase *tc)
{
  ur_setup (tc, false);
  const char *fn = draw_function (tc);
  u64 mask = draw_mask (tc);
  char msg[128];
  snprintf (msg, sizeof msg, "function \"%s\" mask %#llx", fn, (unsigned long long) mask);
  hegel_note (tc, msg);

  const struct ur_func_route *want = NULL;
  int hits = 0;
  for (size_t i = 0; i < ARRAY_SIZE (ur_dp1000_routes); i++) {
    const struct ur_func_route *r = &ur_dp1000_routes[i];
    if (!strcmp (r->function, fn) && (r->valid_pins & mask) == mask) {
      hits++;
      want = r;
    }
  }
  const struct ur_func_route *sentinel = (const struct ur_func_route *) &hits;
  const struct ur_func_route *out = sentinel;
  int ret = ur_find_group_route (ur_pctrl, fn, mask, &out);
  if (hits == 1) {
    HEGEL_ASSERT (ret == 0, "unique covering route but lookup = %d", ret);
    HEGEL_ASSERT (out == want, "lookup returned route %td, want %td",
                  out - ur_dp1000_routes, want - ur_dp1000_routes);
  } else {
    HEGEL_ASSERT (ret == -EINVAL, "%d covering routes but lookup = %d", hits, ret);
    HEGEL_ASSERT (out == sentinel, "failed lookup wrote *route_out");
  }
}

static void test_route_table (hegel_testcase *tc)
{
  ur_setup (tc, false);
  int ri = hegel_draw_int (tc, 0, (int) ARRAY_SIZE (ur_dp1000_routes) - 1);
  const struct ur_func_route *r = &ur_dp1000_routes[ri];
  unsigned int pin = (unsigned int) hegel_draw_int (tc, 0, 63);
  char msg[96];
  snprintf (msg, sizeof msg, "route %d (\"%s\" mode %#x), pin %u", ri, r->function, r->mode, pin);
  hegel_note (tc, msg);
  HEGEL_ASSERT (r->mode == UR_FUNC_DEFAULT || r->mode == UR_FUNC_0 || r->mode == UR_FUNC_1,
                "route %d has mode %#x, not one of the three", ri, r->mode);
  if (r->valid_pins & (1ULL << pin)) {
    const struct ur_port_desc *pd = ur_get_pin_port (ur_pctldev, pin);
    HEGEL_ASSERT (pd != NULL, "route %d lists pin %u, which is not registered", ri, pin);
    HEGEL_ASSERT (pin >= pd->pin_base && pin < pd->pin_base + pd->npins,
                  "pin %u's port covers %u..%u", pin, pd->pin_base, pd->pin_base + pd->npins - 1);
    HEGEL_ASSERT (r->mode == UR_FUNC_DEFAULT || (pd->supported_modes & r->mode),
                  "route %d (mode %#x) lists pin %u whose port supports only %#x", ri, r->mode,
                  pin, pd->supported_modes);
    /* singleton unambiguity */
    const struct ur_func_route *out = NULL;
    int ret = ur_find_group_route (ur_pctrl, r->function, 1ULL << pin, &out);
    HEGEL_ASSERT (ret == 0, "single pin %u is ambiguous for \"%s\" (%d)", pin, r->function, ret);
  }
}

int main (void)
{
  hegel_suite *s = hegel_suite_new ();
  hegel_suite_add (s, "route_lookup", test_route_lookup);
  hegel_suite_add (s, "route_table", test_route_table);
  int rc = hegel_suite_run (s);
  hegel_suite_free (s);
  return rc;
}
