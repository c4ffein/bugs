/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* H10.a: one translation unit holding drivers/comedi/drivers/ni_routes.c and
** every ni_routing table, #included straight from the kernel checkout (found
** through -I$(KERNEL)), plus the test-side helpers and linear-search models
** the test_niroutes_*.c properties share.  Nothing from the kernel is copied.
**
** Include this AFTER hegel_c.h and the libc headers. */
#ifndef NIR_TU_H
#define NIR_TU_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <errno.h>

#include "hegel_c.h"

#include "drivers/comedi/drivers/ni_routes.c"
#include "drivers/comedi/drivers/ni_routing/ni_route_values.c"
#include "drivers/comedi/drivers/ni_routing/ni_route_values/ni_660x.c"
#include "drivers/comedi/drivers/ni_routing/ni_route_values/ni_eseries.c"
#include "drivers/comedi/drivers/ni_routing/ni_route_values/ni_mseries.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes/pxi-6030e.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes/pci-6070e.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes/pci-6220.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes/pci-6221.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes/pxi-6224.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes/pxi-6225.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes/pci-6229.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes/pci-6251.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes/pxi-6251.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes/pxie-6251.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes/pci-6254.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes/pci-6259.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes/pci-6534.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes/pxie-6535.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes/pci-6602.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes/pci-6713.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes/pci-6723.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes/pci-6733.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes/pxi-6733.c"
#include "drivers/comedi/drivers/ni_routing/ni_device_routes/pxie-6738.c"

#define NIR_UNUSED __attribute__ ((unused))

/* Every device table the Makefile builds (ni_routing-objs), listed or not in
** ni_device_routes_list[]. */
static struct ni_device_routes *const nir_all_devices[] = {
  &ni_pxi_6030e_device_routes, &ni_pci_6070e_device_routes, &ni_pci_6220_device_routes,
  &ni_pci_6221_device_routes,  &ni_pxi_6224_device_routes,  &ni_pxi_6225_device_routes,
  &ni_pci_6229_device_routes,  &ni_pci_6251_device_routes,  &ni_pxi_6251_device_routes,
  &ni_pxie_6251_device_routes, &ni_pci_6254_device_routes,  &ni_pci_6259_device_routes,
  &ni_pci_6534_device_routes,  &ni_pxie_6535_device_routes, &ni_pci_6602_device_routes,
  &ni_pci_6713_device_routes,  &ni_pci_6723_device_routes,  &ni_pci_6733_device_routes,
  &ni_pxi_6733_device_routes,  &ni_pxie_6738_device_routes,
};
#define NIR_N_ALL_DEVICES ((int) (sizeof nir_all_devices / sizeof nir_all_devices[0]))

static const struct family_route_values *const nir_all_families[] = {
  &ni_660x_route_values, &ni_eseries_route_values, &ni_mseries_route_values,
};
#define NIR_N_FAMILIES ((int) (sizeof nir_all_families / sizeof nir_all_families[0]))

#define NIR_BASE  ((int) NI_NAMES_BASE)
#define NIR_NUM   ((int) NI_NUM_NAMES)
#define NIR_LAST  (NIR_BASE + NIR_NUM - 1)

/* Run the module's real init (sorts every listed table), then sort the
** tables the list leaves out, so every device table is ready for bsearch.
** Call once from main(), before the runner forks. */
static NIR_UNUSED void nir_setup (void)
{
  int i, listed;
  nir_module_init ();
  for (i = 0; i < NIR_N_ALL_DEVICES; ++i) {
    int j;
    listed = 0;
    for (j = 0; ni_device_routes_list[j]; ++j)
      if (ni_device_routes_list[j] == nir_all_devices[i])
        listed = 1;
    if (!listed)
      ni_sort_device_routes (nir_all_devices[i]);
  }
}

/* ---- models (linear search, explicit bounds) ---- */

static NIR_UNUSED int nir_in_names (long v)
{
  return v >= NIR_BASE && v <= NIR_LAST;
}

/* Table entry for src -> dest, 0 when either is outside the name range. */
static NIR_UNUSED unsigned nir_rv (const u8 *rv, long src, long dest)
{
  if (!nir_in_names (src) || !nir_in_names (dest))
    return 0;
  return rv[(size_t) (dest - NIR_BASE) * NIR_NUM + (size_t) (src - NIR_BASE)];
}

static NIR_UNUSED int nir_model_is_rtsi (long c)
{
  return c >= (long) TRIGGER_LINE (0) && c <= (long) TRIGGER_LINE (7);
}

static NIR_UNUSED int nir_model_is_pfi (long c)
{
  return c >= (long) NI_PFI (0) && c <= (long) NI_PFI (63);
}

static NIR_UNUSED int nir_model_is_ctr (long c)
{
  return c >= (long) NI_CtrSource (0) && c <= (long) NI_CtrSampleClock (7);
}

/* First route set with this dest (linear), or NULL. */
static NIR_UNUSED const struct ni_route_set *
nir_model_find_set (const struct ni_device_routes *dr, int dest)
{
  int i;
  for (i = 0; i < dr->n_route_sets; ++i)
    if (dr->routes[i].dest == dest)
      return &dr->routes[i];
  return NULL;
}

static NIR_UNUSED int nir_model_any_set_has_dest (const struct ni_device_routes *dr, int dest)
{
  return nir_model_find_set (dr, dest) != NULL;
}

static NIR_UNUSED int nir_model_has_src (const struct ni_route_set *rs, int src)
{
  int j;
  for (j = 0; j < rs->n_src; ++j)
    if (rs->src[j] == src)
      return 1;
  return 0;
}

/* Is src -> dest routable with these register values (direct, or for an
** RTSI destination through RGOUT0 or one of the RTSI_BRD muxes)? */
static NIR_UNUSED int nir_model_routable (const u8 *rv, int src, int dest)
{
  int b;
  if (nir_rv (rv, src, dest))
    return 1;
  if (!nir_model_is_rtsi (dest))
    return 0;
  if (nir_rv (rv, src, (long) NI_RGOUT0))
    return 1;
  for (b = 0; b < 4; ++b)
    if (nir_rv (rv, src, (long) NI_RTSI_BRD (b)))
      return 1;
  return 0;
}

/* ni_route_to_register's documented result, computed by linear search. */
static NIR_UNUSED int nir_model_route_to_register (int src, int dest,
                                                   const struct ni_route_tables *t)
{
  const struct ni_route_set *rs;
  unsigned r;
  int b;
  int found_src = 0;
  int i;

  /* any set with this dest that lists src (duplicates handled) */
  rs = NULL;
  for (i = 0; i < t->valid_routes->n_route_sets; ++i)
    if (t->valid_routes->routes[i].dest == dest) {
      rs = &t->valid_routes->routes[i];
      if (nir_model_has_src (rs, src)) {
        found_src = 1;
        break;
      }
    }
  if (!rs || !found_src)
    return -1;
  r = nir_rv (t->route_values, src, dest);
  if (!r && nir_model_is_rtsi (dest)) {
    r = nir_rv (t->route_values, src, (long) NI_RGOUT0);
    if (!r)
      for (b = 0; b < 4; ++b)
        if (nir_rv (t->route_values, src, (long) NI_RTSI_BRD (b)))
          r = 0x40;
  }
  if (!r)
    return -1;
  return (int) (r & 0x7f);
}

/* ---- generators ---- */

static NIR_UNUSED struct ni_route_tables nir_draw_tables (hegel_testcase *tc, int *dev_i,
                                                          int *fam_i)
{
  struct ni_route_tables t;
  int d = hegel_draw_int (tc, 0, NIR_N_ALL_DEVICES - 1);
  int f = hegel_draw_int (tc, 0, NIR_N_FAMILIES - 1);
  char buf[128];
  t.valid_routes = nir_all_devices[d];
  t.route_values = &nir_all_families[f]->register_values[0][0];
  snprintf (buf, sizeof buf, "device %s, family %s", nir_all_devices[d]->device,
            nir_all_families[f]->family);
  hegel_note (tc, buf);
  if (dev_i)
    *dev_i = d;
  if (fam_i)
    *fam_i = f;
  return t;
}

/* A signal identifier: often a name that the device table mentions, else
** any name, any small register-like value, a boundary, or any int. */
static NIR_UNUSED int nir_draw_signal (hegel_testcase *tc, const struct ni_device_routes *dr,
                                       int want_src, int dest_hint)
{
  static const int edges[] = {
    0, 1, -1, 0x7f, 0x80, 0xff, 0x100, 0x7fff, NIR_BASE - 1, NIR_BASE, NIR_LAST,
    NIR_LAST + 1, 0xffff, 0x10000, INT_MAX, INT_MIN,
  };
  int kind = hegel_draw_int (tc, 0, 5);
  switch (kind) {
  case 0:
  case 1:
    if (dr->n_route_sets > 0) {
      const struct ni_route_set *rs = NULL;
      if (want_src && dest_hint)
        rs = nir_model_find_set (dr, dest_hint);
      if (!rs)
        rs = &dr->routes[hegel_draw_int (tc, 0, dr->n_route_sets - 1)];
      if (want_src && rs->n_src > 0)
        return rs->src[hegel_draw_int (tc, 0, rs->n_src - 1)];
      return rs->dest;
    }
    return hegel_draw_int (tc, NIR_BASE, NIR_LAST);
  case 2:
    return hegel_draw_int (tc, NIR_BASE, NIR_LAST);
  case 3:
    return hegel_draw_int (tc, -2, 0x200);
  case 4:
    return edges[hegel_draw_int (tc, 0, (int) (sizeof edges / sizeof edges[0]) - 1)];
  default:
    return hegel_draw_int (tc, INT_MIN, INT_MAX);
  }
}

#endif /* NIR_TU_H */
