/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (contract from kernel-doc, ni_assign_device_routes in
** drivers/comedi/drivers/ni_routes.c): for any family name, board name and
** optional alternate name (known names, near misses, arbitrary text):
**   - it returns 0 iff the family is in ni_all_route_values[] and the board
**     (or, when the board is not listed, the alternate) is in
**     ni_device_routes_list[]; -ENODATA otherwise;
**   - tables->route_values is the family's register_values (or NULL),
**     tables->valid_routes the first listed device with that name, the
**     board taking precedence over the alternate (or NULL): the struct is
**     cleared first, so stale pointers never survive ("may be partially
**     filled", never garbage);
**   - on success the tables are usable: ni_count_valid_routes equals
**     ni_get_valid_routes(t, 0, NULL). */
#include "niroutes_tu.h"

static const char *const known[] = {
  "ni_660x", "ni_eseries", "ni_mseries", "ni_660X", "ni_", "", "ni_mseries ",
  "pci-6251", "pcie-6251", "pci-6259", "pxi-6030e", "pci-6602", "pxie-6535", "pxie-6738",
  "pci-625", "pci-62511", "PCI-6251", "pxi-6733", "pci-6070e",
};
#define N_KNOWN ((int) (sizeof known / sizeof known[0]))

static const char *draw_name (hegel_testcase *tc, char *buf, int cap)
{
  if (hegel_draw_int (tc, 0, 3) > 0)
    return known[hegel_draw_int (tc, 0, N_KNOWN - 1)];
  hegel_draw_text (tc, 0, 12, buf, cap);
  return buf;
}

static const u8 *model_family (const char *name)
{
  int i;
  for (i = 0; ni_all_route_values[i]; ++i)
    if (strcmp (ni_all_route_values[i]->family, name) == 0)
      return &ni_all_route_values[i]->register_values[0][0];
  return NULL;
}

static const struct ni_device_routes *model_board (const char *name)
{
  int i;
  for (i = 0; ni_device_routes_list[i]; ++i)
    if (strcmp (ni_device_routes_list[i]->device, name) == 0)
      return ni_device_routes_list[i];
  return NULL;
}

static void test_assign (hegel_testcase *tc)
{
  char fb[64], bb[64], ab[64];
  const char *family = draw_name (tc, fb, sizeof fb);
  const char *board = draw_name (tc, bb, sizeof bb);
  const char *alt = hegel_draw_bool (tc) ? draw_name (tc, ab, sizeof ab) : NULL;
  struct ni_route_tables t;
  const u8 *want_rv;
  const struct ni_device_routes *want_dr;
  int ret, want_ret;
  char note[256];

  snprintf (note, sizeof note, "family '%s', board '%s', alt %s%s%s", family, board,
            alt ? "'" : "", alt ? alt : "NULL", alt ? "'" : "");
  hegel_note (tc, note);

  memset (&t, 0xa5, sizeof t); /* stale garbage the call must clear */
  ret = ni_assign_device_routes (family, board, alt, &t);

  want_rv = model_family (family);
  want_dr = model_board (board);
  if (!want_dr && alt)
    want_dr = model_board (alt);
  want_ret = (want_rv && want_dr) ? 0 : -ENODATA;

  HEGEL_ASSERT (ret == want_ret, "ni_assign_device_routes = %d, want %d", ret, want_ret);
  HEGEL_ASSERT (t.route_values == want_rv, "route_values %p, want %p",
                (const void *) t.route_values, (const void *) want_rv);
  HEGEL_ASSERT (t.valid_routes == want_dr, "valid_routes %p, want %p",
                (const void *) t.valid_routes, (const void *) want_dr);
  if (ret == 0)
    HEGEL_ASSERT (ni_count_valid_routes (&t) == ni_get_valid_routes (&t, 0, NULL),
                  "count %u != get(0) %u", ni_count_valid_routes (&t),
                  ni_get_valid_routes (&t, 0, NULL));
}

int main (void)
{
  nir_setup ();
  hegel_run_test_n (test_assign, 1000);
  return 0;
}
