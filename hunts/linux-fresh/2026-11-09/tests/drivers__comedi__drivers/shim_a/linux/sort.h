/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* H10.a shim: kernel sort(base, num, size, cmp, swap) -> qsort (swap is
** always NULL in ni_routes.c).  num == 0 skips qsort (nonnull base). */
#ifndef NIR_SHIM_LINUX_SORT_H
#define NIR_SHIM_LINUX_SORT_H
#include <stdlib.h>
static inline void nir_shim_sort (void *base, size_t num, size_t size,
                                  int (*cmp) (const void *, const void *),
                                  void (*swap) (void *, void *, int))
{
  (void) swap;
  if (num > 1)
    qsort (base, num, size, cmp);
}
#define sort(base, num, size, cmp, swap) nir_shim_sort ((base), (num), (size), (cmp), (swap))
#endif
