/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (model, drivers/comedi/drivers/ni_routes.c): on a generated
** ni_device_routes (0..12 route sets, dest != 0 any int, duplicates
** allowed; each set 0..10 nonzero int sources, duplicates allowed, both
** lists 0-terminated as in the generated tables), ni_sort_device_routes:
**   - sets n_route_sets to the number of sets and each n_src to its count;
**   - permutes the sets (each set keeps its own dest and src array) into
**     nondecreasing dest order, and sorts each src array into a
**     nondecreasing permutation of itself, terminator untouched;
** and afterwards, for any key:
**   - ni_find_route_set(key) is NULL iff no set has dest == key, else a set
**     of this table with dest == key;
**   - ni_route_set_has_source(set, key) equals a linear scan of that set.
** Comparators must not overflow on INT_MIN / INT_MAX (UBSan). */
#include "niroutes_tu.h"

#define MAX_SETS 12
#define MAX_SRC 10

static int draw_value (hegel_testcase *tc)
{
  int v;
  switch (hegel_draw_int (tc, 0, 3)) {
  case 0:
    v = hegel_draw_int (tc, -3, 6); /* collisions */
    break;
  case 1:
    v = hegel_draw_int (tc, NIR_BASE, NIR_LAST);
    break;
  case 2:
    v = hegel_draw_bool (tc) ? INT_MIN : INT_MAX;
    break;
  default:
    v = hegel_draw_int (tc, INT_MIN, INT_MAX);
  }
  return v == 0 ? 1 : v;
}

static int count_in (const int *a, int n, int v)
{
  int i, c = 0;
  for (i = 0; i < n; ++i)
    c += a[i] == v;
  return c;
}

static void test_sort (hegel_testcase *tc)
{
  struct ni_device_routes dr;
  int n_sets = hegel_draw_int (tc, 0, MAX_SETS);
  int orig_dest[MAX_SETS], orig_n[MAX_SETS];
  int *orig_src[MAX_SETS], *copy_src[MAX_SETS];
  int i, j, k, key;
  const struct ni_route_set *found;

  dr.device = "generated";
  dr.n_route_sets = -1;
  dr.routes = hegel_alloc (tc, (size_t) (n_sets + 1) * sizeof *dr.routes);
  hegel_start_span (tc, HEGEL_SPAN_LIST);
  for (i = 0; i < n_sets; ++i) {
    int n_src;
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    orig_dest[i] = draw_value (tc);
    n_src = hegel_draw_int (tc, 0, MAX_SRC);
    orig_n[i] = n_src;
    orig_src[i] = hegel_alloc (tc, (size_t) (n_src + 1) * sizeof (int));
    copy_src[i] = hegel_alloc (tc, (size_t) (n_src + 1) * sizeof (int));
    for (j = 0; j < n_src; ++j)
      orig_src[i][j] = copy_src[i][j] = draw_value (tc);
    dr.routes[i].dest = orig_dest[i];
    dr.routes[i].n_src = -1;
    dr.routes[i].src = orig_src[i];
    hegel_stop_span (tc, 0);
  }
  hegel_stop_span (tc, 0);

  ni_sort_device_routes (&dr);

  HEGEL_ASSERT (dr.n_route_sets == n_sets, "n_route_sets %d, built %d", dr.n_route_sets, n_sets);
  HEGEL_ASSERT (dr.routes[n_sets].dest == 0, "terminator set moved");
  for (i = 0; i < n_sets; ++i) {
    const struct ni_route_set *rs = &dr.routes[i];
    int o = -1;
    for (k = 0; k < n_sets; ++k)
      if (orig_src[k] == rs->src)
        o = k;
    HEGEL_ASSERT (o >= 0, "set %d carries a src array that was never built", i);
    HEGEL_ASSERT (rs->dest == orig_dest[o], "set %d: dest %d, its src array came with dest %d",
                  i, rs->dest, orig_dest[o]);
    HEGEL_ASSERT (rs->n_src == orig_n[o], "dest %d: n_src %d, built %d", rs->dest, rs->n_src,
                  orig_n[o]);
    if (i > 0)
      HEGEL_ASSERT (dr.routes[i - 1].dest <= rs->dest, "dests out of order at %d: %d > %d", i,
                    dr.routes[i - 1].dest, rs->dest);
    HEGEL_ASSERT (rs->src[orig_n[o]] == 0, "dest %d: src terminator overwritten", rs->dest);
    for (j = 0; j < orig_n[o]; ++j) {
      if (j > 0)
        HEGEL_ASSERT (rs->src[j - 1] <= rs->src[j], "dest %d: srcs out of order at %d",
                      rs->dest, j);
      HEGEL_ASSERT (count_in (rs->src, orig_n[o], rs->src[j]) ==
                    count_in (copy_src[o], orig_n[o], rs->src[j]),
                    "dest %d: sorted srcs are not a permutation (value %d)", rs->dest,
                    rs->src[j]);
    }
  }

  key = hegel_draw_bool (tc) && n_sets > 0 ? orig_dest[hegel_draw_int (tc, 0, n_sets - 1)]
                                           : draw_value (tc);
  found = ni_find_route_set (key, &dr);
  if (!nir_model_any_set_has_dest (&dr, key)) {
    HEGEL_ASSERT (found == NULL, "ni_find_route_set(%d) found a set; no set has that dest",
                  key);
    return;
  }
  HEGEL_ASSERT (found != NULL, "ni_find_route_set(%d) = NULL; a set has that dest", key);
  HEGEL_ASSERT (found >= dr.routes && found < dr.routes + n_sets && found->dest == key,
                "ni_find_route_set(%d) returned a wrong set", key);

  key = hegel_draw_bool (tc) && found->n_src > 0 ? found->src[hegel_draw_int (tc, 0,
                                                                              found->n_src - 1)]
                                                 : draw_value (tc);
  HEGEL_ASSERT ((int) ni_route_set_has_source (found, key) == nir_model_has_src (found, key),
                "ni_route_set_has_source(dest %d, %d) = %d", found->dest, key,
                (int) ni_route_set_has_source (found, key));
}

int main (void)
{
  hegel_run_test_n (test_sort, 1000);
  return 0;
}
