/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (contract + differential, drivers/comedi/drivers/ni_routes.c,
** INSN_DEVICE_CONFIG_GET_ROUTES): for any device table, any family and any
** user buffer size n_pairs:
**   - ni_count_valid_routes() equals a model count (each listed src->dest
**     that is routable directly, or for an RTSI dest via RGOUT0/RTSI_BRD);
**   - ni_get_valid_routes(t, 0, NULL) returns that count (kernel-doc);
**   - with n_pairs > 0 and a buffer of exactly 2 * n_pairs unsigned ints
**     (malloc'd, so ASan sees a write past it), it returns
**     min(n_pairs, count), writes exactly those pairs, in the model's order,
**     and leaves the rest of the buffer untouched;
**   - every returned pair is accepted by route_is_valid() (the two code
**     paths, count/get and route_to_register, must agree on validity);
**   - with pair_data NULL and n_pairs > 0 it returns 0 (code, not doc). */
#include "niroutes_tu.h"

#define SENTINEL 0xdeadbeefu

static unsigned model_count (const struct ni_route_tables *t, unsigned *pairs, unsigned cap)
{
  const struct ni_device_routes *dr = t->valid_routes;
  unsigned n = 0;
  int i, j;
  for (i = 0; i < dr->n_route_sets; ++i)
    for (j = 0; j < dr->routes[i].n_src; ++j)
      if (nir_model_routable (t->route_values, dr->routes[i].src[j], dr->routes[i].dest)) {
        if (pairs && n < cap) {
          pairs[2 * n] = (unsigned) dr->routes[i].src[j];
          pairs[2 * n + 1] = (unsigned) dr->routes[i].dest;
        }
        ++n;
      }
  return n;
}

static void test_get_routes (hegel_testcase *tc)
{
  struct ni_route_tables t = nir_draw_tables (tc, NULL, NULL);
  unsigned want = model_count (&t, NULL, 0);
  unsigned count = ni_count_valid_routes (&t);
  unsigned n_pairs, got, expect, k;
  unsigned *buf, *model;
  char note[64];

  HEGEL_ASSERT (count == want, "%s: ni_count_valid_routes = %u, model %u",
                t.valid_routes->device, count, want);
  HEGEL_ASSERT (ni_get_valid_routes (&t, 0, NULL) == count,
                "ni_get_valid_routes(n_pairs = 0) != ni_count_valid_routes = %u", count);

  n_pairs = (unsigned) hegel_draw_int (tc, 1, (int) count + 8);
  snprintf (note, sizeof note, "count %u, n_pairs %u", count, n_pairs);
  hegel_note (tc, note);

  buf = malloc (2 * (size_t) n_pairs * sizeof *buf);
  model = hegel_alloc (tc, 2 * (size_t) n_pairs * sizeof *model);
  if (!buf) {
    hegel_health_fail ("malloc");
    return;
  }
  for (k = 0; k < 2 * n_pairs; ++k)
    buf[k] = SENTINEL;
  model_count (&t, model, n_pairs);

  got = ni_get_valid_routes (&t, n_pairs, buf);
  expect = count < n_pairs ? count : n_pairs;
  if (count == 0)
    expect = 0;
  HEGEL_ASSERT (got == expect, "%s: ni_get_valid_routes(n_pairs %u) = %u, want %u",
                t.valid_routes->device, n_pairs, got, expect);
  for (k = 0; k < got; ++k) {
    HEGEL_ASSERT (buf[2 * k] == model[2 * k] && buf[2 * k + 1] == model[2 * k + 1],
                  "pair %u = (%u, %u), model (%u, %u)", k, buf[2 * k], buf[2 * k + 1],
                  model[2 * k], model[2 * k + 1]);
    HEGEL_ASSERT (route_is_valid ((int) buf[2 * k], (int) buf[2 * k + 1], &t),
                  "%s: GET_ROUTES pair %u (%u -> %u) rejected by route_is_valid",
                  t.valid_routes->device, k, buf[2 * k], buf[2 * k + 1]);
  }
  for (k = 2 * got; k < 2 * n_pairs; ++k)
    HEGEL_ASSERT (buf[k] == SENTINEL, "buffer word %u written past the %u returned pairs", k,
                  got);
  free (buf);

  if (count > 0)
    HEGEL_ASSERT (ni_get_valid_routes (&t, n_pairs, NULL) == 0,
                  "ni_get_valid_routes(n_pairs %u, NULL) != 0", n_pairs);
}

int main (void)
{
  nir_setup ();
  hegel_run_test_n (test_get_routes, 500);
  return 0;
}
