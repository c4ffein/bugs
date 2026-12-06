/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (round trip, drivers/comedi/drivers/ni_routes.c): name ->
** register value -> name.  For any family and any NI names src, dest with
** r = ni_lookup_route_register(src, dest) >= 0:
**   - s = ni_find_route_source(r, dest) is a name (>= NI_NAMES_BASE), never
**     -EINVAL, and ni_lookup_route_register(s, dest) == r (the inverse finds
**     a source with that register value);
**   - route_register_is_valid(r, dest) holds, and
**     ni_get_reg_value(r, dest) == r (a direct register value passes as-is).
** Robustness half: for any int dest and any u8 value, ni_find_route_source
** returns -EINVAL or a name in range, without reading outside the table
** (ASan), and -EINVAL when the tables have no route values.
** (Uniqueness of the inverse is a separate test,
** test_niroutes_regval_unique.c.) */
#include "niroutes_tu.h"

static void test_roundtrip (hegel_testcase *tc)
{
  struct ni_route_tables t = nir_draw_tables (tc, NULL, NULL);
  int dest = nir_draw_signal (tc, t.valid_routes, 0, 0);
  int src = nir_draw_signal (tc, t.valid_routes, 1, dest);
  unsigned raw = (unsigned) hegel_draw_int (tc, 0, 255);
  struct ni_route_tables empty = { .valid_routes = t.valid_routes, .route_values = NULL };
  s8 r;
  int s;
  char buf[96];

  snprintf (buf, sizeof buf, "src %d, dest %d, raw %u", src, dest, raw);
  hegel_note (tc, buf);

  /* robustness */
  s = ni_find_route_source ((u8) raw, dest, &t);
  HEGEL_ASSERT (s == -EINVAL || nir_in_names (s),
                "ni_find_route_source(%u, %d) = %d: neither -EINVAL nor a name", raw, dest, s);
  if (s != -EINVAL)
    HEGEL_ASSERT (nir_rv (t.route_values, s, dest) == (0x80u | (raw & 0x7f)),
                  "ni_find_route_source(%u, %d) = %d whose cell is 0x%x", raw, dest, s,
                  nir_rv (t.route_values, s, dest));
  HEGEL_ASSERT (ni_find_route_source ((u8) raw, dest, &empty) == -EINVAL,
                "ni_find_route_source without route values != -EINVAL");

  /* round trip */
  r = ni_lookup_route_register (src, dest, &t);
  if (r < 0 && nir_in_names (dest)) {
    /* steer to a set cell of this destination's row, when it has one */
    int n_set = 0, pick, c;
    for (c = NIR_BASE; c <= NIR_LAST; ++c)
      n_set += nir_rv (t.route_values, c, dest) != 0;
    if (n_set > 0) {
      pick = hegel_draw_int (tc, 0, n_set - 1);
      for (c = NIR_BASE; c <= NIR_LAST; ++c)
        if (nir_rv (t.route_values, c, dest) && pick-- == 0) {
          src = c;
          break;
        }
      r = ni_lookup_route_register (src, dest, &t);
    }
  }
  if (r < 0)
    return;
  HEGEL_ASSERT (r <= 0x7f, "lookup(%d, %d) = %d > 0x7f", src, dest, (int) r);
  s = ni_find_route_source ((u8) r, dest, &t);
  HEGEL_ASSERT (s != -EINVAL, "lookup(%d, %d) = %d but ni_find_route_source(%d, %d) = -EINVAL",
                src, dest, (int) r, (int) r, dest);
  HEGEL_ASSERT (nir_in_names (s), "ni_find_route_source(%d, %d) = %d, not a name", (int) r,
                dest, s);
  HEGEL_ASSERT (ni_lookup_route_register (s, dest, &t) == r,
                "inverse source %d of register %d at dest %d looks up as %d", s, (int) r, dest,
                (int) ni_lookup_route_register (s, dest, &t));
  HEGEL_ASSERT (route_register_is_valid ((u8) r, dest, &t),
                "route_register_is_valid(%d, %d) false for a table value", (int) r, dest);
  HEGEL_ASSERT (ni_get_reg_value (r, dest, &t) == r, "ni_get_reg_value(%d, %d) = %d", (int) r,
                dest, ni_get_reg_value (r, dest, &t));
}

int main (void)
{
  nir_setup ();
  hegel_run_test_n (test_roundtrip, 2000);
  return 0;
}
