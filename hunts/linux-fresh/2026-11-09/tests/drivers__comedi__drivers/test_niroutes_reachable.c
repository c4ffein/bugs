/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (table consistency, drivers/comedi/drivers/ni_routing): every
** device-routes table the build compiles (the ni_routing-objs list in
** drivers/comedi/drivers/Makefile, declared in ni_device_routes/all.h) is
** reachable by its own name: ni_assign_device_routes(family, D->device,
** NULL, &t) succeeds for a known family and selects D, and the module init
** sorted D (n_route_sets set, dests nondecreasing).  A table missing from
** ni_device_routes_list[] is built and shipped but never used, and its
** routes are never sorted.
** Reading v7.4-rc2: pxie-6535.c and pxie-6738.c are built and declared but
** not listed, so this is expected RED on those two (which no board name in
** ni_pcimio.c / ni_660x.c / ni_pcidio.c asks for today: low severity; the
** failure is the report).  This test does not call nir_setup's extra sort:
** it runs only the module's own init. */
#include "niroutes_tu.h"

static void test_reachable (hegel_testcase *tc)
{
  int d = hegel_draw_int (tc, 0, NIR_N_ALL_DEVICES - 1);
  int f = hegel_draw_int (tc, 0, NIR_N_FAMILIES - 1);
  const struct ni_device_routes *dev = nir_all_devices[d];
  struct ni_route_tables t;
  int ret, n = 0;

  hegel_note (tc, dev->device);
  ret = ni_assign_device_routes (nir_all_families[f]->family, dev->device, NULL, &t);
  HEGEL_ASSERT (ret == 0 && t.valid_routes == dev,
                "device table '%s' is built but ni_assign_device_routes cannot select it "
                "(ret %d)", dev->device, ret);
  while (dev->routes[n].dest != 0)
    ++n;
  HEGEL_ASSERT (dev->n_route_sets == n, "'%s' was never prepared by the module init "
                "(n_route_sets %d, %d sets)", dev->device, dev->n_route_sets, n);
}

int main (void)
{
  nir_module_init ();
  hegel_run_test_n (test_reachable, 500);
  return 0;
}
