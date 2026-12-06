/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* net/xfrm/xfrm_algo.c, included by path (its tables and lookups), with a
** fake crypto API whose per-name availability the test sets. */
#ifndef XFRM_ALGO_HARNESS_H
#define XFRM_ALGO_HARNESS_H

#include "hegel_c.h"
#include <net/xfrm.h>

#include "net/xfrm/xfrm_algo.c"

void xshim_bug (const char *cond, const char *file, int line)
{
  static char msg[256];
  snprintf (msg, sizeof msg, "kernel BUG/WARN(%s) at %s:%d", cond, file, line);
  hegel_fail_with_origin ("kernel BUG/WARN", msg);
}

/* Availability: a crypto name is "present" when it is listed here.  The
** kinds keep the four crypto_has_* namespaces apart. */
enum { XA_AEAD, XA_AHASH, XA_SKCIPHER, XA_ACOMP, XA_NKINDS };
#define XA_MAX_PRESENT 64
static const char *g_present[XA_NKINDS][XA_MAX_PRESENT];
static int g_n_present[XA_NKINDS];
static int g_crypto_calls;

static int xa_has (int kind, const char *name)
{
  g_crypto_calls++;
  for (int i = 0; i < g_n_present[kind]; i++)
    if (strcmp (g_present[kind][i], name) == 0)
      return 1;
  return 0;
}
int crypto_has_aead (const char *n, u32 t, u32 m) { (void) t; (void) m; return xa_has (XA_AEAD, n); }
int crypto_has_ahash (const char *n, u32 t, u32 m) { (void) t; (void) m; return xa_has (XA_AHASH, n); }
int crypto_has_skcipher (const char *n, u32 t, u32 m) { (void) t; (void) m; return xa_has (XA_SKCIPHER, n); }
int crypto_has_acomp (const char *n, u32 t, u32 m) { (void) t; (void) m; return xa_has (XA_ACOMP, n); }

/* The four tables, addressable by kind. */
static struct xfrm_algo_desc *xa_list (int kind, int *n)
{
  switch (kind) {
  case XA_AEAD:     *n = (int) ARRAY_SIZE (aead_list); return aead_list;
  case XA_AHASH:    *n = aalg_entries (); return aalg_list;
  case XA_SKCIPHER: *n = ealg_entries (); return ealg_list;
  default:          *n = calg_entries (); return calg_list;
  }
}

static void xa_reset (void)
{
  memset (g_n_present, 0, sizeof g_n_present);
  g_crypto_calls = 0;
  for (int k = 0; k < XA_NKINDS; k++) {
    int n;
    struct xfrm_algo_desc *l = xa_list (k, &n);
    for (int i = 0; i < n; i++)
      l[i].available = 0;
  }
}

/* Draw which table entries' crypto names the fake crypto API knows. */
static void xa_draw_present (hegel_testcase *tc)
{
  for (int k = 0; k < XA_NKINDS; k++) {
    int n;
    struct xfrm_algo_desc *l = xa_list (k, &n);
    for (int i = 0; i < n && g_n_present[k] < XA_MAX_PRESENT; i++)
      if (hegel_draw_bool (tc))
        g_present[k][g_n_present[k]++] = l[i].name;
  }
}

static void xa_all_present (void)
{
  for (int k = 0; k < XA_NKINDS; k++) {
    int n;
    struct xfrm_algo_desc *l = xa_list (k, &n);
    for (int i = 0; i < n && g_n_present[k] < XA_MAX_PRESENT; i++)
      g_present[k][g_n_present[k]++] = l[i].name;
  }
}

#endif
