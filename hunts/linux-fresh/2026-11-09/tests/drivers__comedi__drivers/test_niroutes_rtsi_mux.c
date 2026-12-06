/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (contract from kernel-doc, ni_route_to_register +
** ni_rtsi_route_requires_mux in drivers/comedi/drivers/ni_routes.{c,h}): for
** a route src -> TRIGGER_LINE(i) the device lists, with
** r = ni_route_to_register(src, dest) >= 0, the drivers decide from BIT(6)
** alone whether to go through an RTSI_BRD mux (ni_mio_common.c set/test
** route).  So:
**   - ni_rtsi_route_requires_mux(r) holds iff the family has neither a
**     direct src->dest nor a src->RGOUT0 value (only RTSI_BRD ones), and
**     then r == BIT(6) exactly ("bits 0:5 zero, bit 6 one, bit 7 zero");
**   - otherwise r is the direct value, or the RGOUT0 value when there is no
**     direct one, and it must not have BIT(6) set (else it reads as "needs
**     mux" and the driver programs the wrong path);
**   - when a mux is needed, some RTSI_BRD(b) has
**     ni_lookup_route_register(src, RTSI_BRD(b)) >= 0, as the driver's
**     follow-up lookup expects. */
#include "niroutes_tu.h"

static void test_mux (hegel_testcase *tc)
{
  struct ni_route_tables t = nir_draw_tables (tc, NULL, NULL);
  int line = hegel_draw_int (tc, 0, 7);
  int dest = (int) TRIGGER_LINE (line);
  const struct ni_route_set *rs = nir_model_find_set (t.valid_routes, dest);
  int src, b, r, any_brd = 0;
  unsigned direct, rgout;
  char buf[96];

  if (!rs || rs->n_src == 0)
    return; /* this device lists no route to this line */
  src = rs->src[hegel_draw_int (tc, 0, rs->n_src - 1)];
  snprintf (buf, sizeof buf, "src %d -> TRIGGER_LINE(%d)", src, line);
  hegel_note (tc, buf);

  r = ni_route_to_register (src, dest, &t);
  if (r < 0)
    return;
  direct = nir_rv (t.route_values, src, dest);
  rgout = nir_rv (t.route_values, src, (long) NI_RGOUT0);
  for (b = 0; b < 4; ++b)
    if (ni_lookup_route_register (src, (int) NI_RTSI_BRD (b), &t) >= 0)
      any_brd = 1;

  if (!direct && !rgout) {
    HEGEL_ASSERT (ni_rtsi_route_requires_mux ((s8) r) && r == 0x40,
                  "RTSI_BRD-only route %d -> %d: r = 0x%x, want BIT(6)", src, dest, r);
    HEGEL_ASSERT (any_brd, "mux route %d -> %d but no RTSI_BRD lookup succeeds", src, dest);
  } else {
    unsigned want = (direct ? direct : rgout) & 0x7f;
    HEGEL_ASSERT ((unsigned) r == want, "route %d -> %d: r = 0x%x, want 0x%x", src, dest, r,
                  want);
    HEGEL_ASSERT (!ni_rtsi_route_requires_mux ((s8) r),
                  "route %d -> %d has register value 0x%x with BIT(6) set: reads as 'needs "
                  "RTSI_BRD mux'", src, dest, r);
  }
}

int main (void)
{
  nir_setup ();
  hegel_run_test_n (test_mux, 1000);
  return 0;
}
