/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (drivers/comedi/drivers/ni_routing tables, after the module's
** init sort, ni_sort_device_routes):
**   for every device table D and every route-values family F:
**   - D->n_route_sets counts exactly the sets before the dest == 0
**     terminator, and each set's n_src counts the sources before its 0;
**   - destinations are strictly increasing (sorted AND unique: a duplicate
**     destination splits its sources over two sets, and the bsearch in
**     ni_find_route_set then sees only one of them);
**   - each set's sources are strictly increasing (a duplicate source is
**     counted twice by ni_count_valid_routes / ni_get_valid_routes);
**   - every dest and src is a global NI name, in [NI_NAMES_BASE,
**     NI_NAMES_BASE + NI_NUM_NAMES), the range the RVi() lookups index with
**     no bounds check in ni_count_valid_routes / ni_route_to_register;
**   - ni_find_route_set (bsearch) returns exactly the linear-search set for
**     every listed dest, and ni_route_set_has_source agrees for every src;
**   - in F, every entry is 0 (unset) or carries the 0x80 "set" mark.
** The draw picks D, F and one table cell; the loops then check all of D. */
#include "niroutes_tu.h"

static void check_device (const struct ni_device_routes *dr)
{
  int n = 0, i, j;
  while (dr->routes[n].dest != 0)
    ++n;
  HEGEL_ASSERT (n == dr->n_route_sets, "%s: n_route_sets %d, terminator after %d sets",
                dr->device, dr->n_route_sets, n);
  for (i = 0; i < dr->n_route_sets; ++i) {
    const struct ni_route_set *rs = &dr->routes[i];
    const struct ni_route_set *found;
    int m = 0;
    HEGEL_ASSERT (nir_in_names (rs->dest), "%s: set %d dest %d outside the NI names",
                  dr->device, i, rs->dest);
    if (i > 0)
      HEGEL_ASSERT (dr->routes[i - 1].dest < rs->dest,
                    "%s: dests not strictly increasing at set %d (%d then %d)", dr->device, i,
                    dr->routes[i - 1].dest, rs->dest);
    HEGEL_ASSERT (rs->src != NULL, "%s: set %d (dest %d) has no src list", dr->device, i,
                  rs->dest);
    while (rs->src[m])
      ++m;
    HEGEL_ASSERT (m == rs->n_src, "%s: dest %d n_src %d, terminator after %d", dr->device,
                  rs->dest, rs->n_src, m);
    for (j = 0; j < rs->n_src; ++j) {
      HEGEL_ASSERT (nir_in_names (rs->src[j]), "%s: dest %d src[%d] = %d outside the NI names",
                    dr->device, rs->dest, j, rs->src[j]);
      if (j > 0)
        HEGEL_ASSERT (rs->src[j - 1] < rs->src[j],
                      "%s: dest %d sources not strictly increasing at %d (%d then %d)",
                      dr->device, rs->dest, j, rs->src[j - 1], rs->src[j]);
      HEGEL_ASSERT (ni_route_set_has_source (rs, rs->src[j]),
                    "%s: dest %d: ni_route_set_has_source misses listed src %d", dr->device,
                    rs->dest, rs->src[j]);
    }
    found = ni_find_route_set (rs->dest, dr);
    HEGEL_ASSERT (found == nir_model_find_set (dr, rs->dest),
                  "%s: ni_find_route_set(%d) = %p, linear search = %p", dr->device, rs->dest,
                  (const void *) found, (const void *) nir_model_find_set (dr, rs->dest));
  }
}

static void test_tables (hegel_testcase *tc)
{
  int d, f;
  struct ni_route_tables t = nir_draw_tables (tc, &d, &f);
  int src = hegel_draw_int (tc, NIR_BASE, NIR_LAST);
  int dest = hegel_draw_int (tc, NIR_BASE, NIR_LAST);
  unsigned cell;

  check_device (t.valid_routes);

  cell = nir_rv (t.route_values, src, dest);
  HEGEL_ASSERT (cell == 0 || (cell & 0x80),
                "%s: register_values[%d][%d] = 0x%x is set but lacks the 0x80 mark",
                nir_all_families[f]->family, dest - NIR_BASE, src - NIR_BASE, cell);
}

int main (void)
{
  nir_setup ();
  hegel_run_test_n (test_tables, 500);
  return 0;
}
