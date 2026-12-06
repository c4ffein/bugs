/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (strict round trip, drivers/comedi/drivers/ni_routing tables via
** ni_routes.c): for one destination, a register value names one source.
** For any family and any set cell (src, dest) of its register_values table,
** with r = ni_lookup_route_register(src, dest), ni_find_route_source(r, dest)
** == src.  ni_find_route_source returns the FIRST source whose cell holds
** V(r); if two sources share a register value for the same destination,
** reading a route back from the hardware register (the drivers'
** get_route_source paths) names the other one.
** A failure names the family, dest and both sources: it is a table entry
** to check against NI's documentation (an intentional alias, such as two
** names for one pin, is possible; each one found is worth listing).
** The set cells are collected once in main(), so no case is rejected. */
#include "niroutes_tu.h"

#define MAX_CELLS (NIR_NUM * NIR_NUM)
static int cell_src[NIR_N_FAMILIES][MAX_CELLS];
static int cell_dest[NIR_N_FAMILIES][MAX_CELLS];
static int cell_n[NIR_N_FAMILIES];

static void collect_cells (void)
{
  int f, s, d;
  for (f = 0; f < NIR_N_FAMILIES; ++f) {
    const u8 *rv = &nir_all_families[f]->register_values[0][0];
    for (d = NIR_BASE; d <= NIR_LAST; ++d)
      for (s = NIR_BASE; s <= NIR_LAST; ++s)
        if (nir_rv (rv, s, d)) {
          cell_src[f][cell_n[f]] = s;
          cell_dest[f][cell_n[f]] = d;
          ++cell_n[f];
        }
  }
}

static void test_unique (hegel_testcase *tc)
{
  int f = hegel_draw_int (tc, 0, NIR_N_FAMILIES - 1);
  struct ni_route_tables t = { .valid_routes = NULL,
                               .route_values = &nir_all_families[f]->register_values[0][0] };
  int k, src, dest, s;
  s8 r;

  if (cell_n[f] == 0)
    return;
  k = hegel_draw_int (tc, 0, cell_n[f] - 1);
  src = cell_src[f][k];
  dest = cell_dest[f][k];
  r = ni_lookup_route_register (src, dest, &t);
  HEGEL_ASSERT (r >= 0, "%s: set cell (%d -> %d) looks up as %d", nir_all_families[f]->family,
                src, dest, (int) r);
  s = ni_find_route_source ((u8) r, dest, &t);
  HEGEL_ASSERT (s == src,
                "%s: dest %d (B=%d): sources %d (B=%d) and %d (B=%d) share register value %d",
                nir_all_families[f]->family, dest, dest - NIR_BASE, src, src - NIR_BASE, s,
                s - NIR_BASE, (int) r);
}

int main (void)
{
  nir_setup ();
  collect_cells ();
  hegel_run_test_n (test_unique, 2000);
  return 0;
}
