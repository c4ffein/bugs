/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/slab.h>, ahead of tools/include's on the path:
** kzalloc is calloc of exactly the requested size (so the sanitizer sees a
** one-byte overrun), counted, and able to fail on a chosen call. */
#ifndef HEGEL_CMAC_SLAB_H
#define HEGEL_CMAC_SLAB_H

#include <stdlib.h>
#include <linux/types.h>        /* tools/include: size_t, gfp_t, GFP_KERNEL */

struct hk_slab_state {
  long calls;                   /* kzalloc calls so far */
  long fail_at;                 /* the call (0-based) that returns NULL; -1 = none */
  long live;                    /* allocations not yet freed */
};

static struct hk_slab_state hk_slab = { 0, -1, 0 };

static inline void *kzalloc (size_t size, gfp_t gfp)
{
  long  n = hk_slab.calls++;
  void *p;

  (void) gfp;
  if (n == hk_slab.fail_at)
    return NULL;
  p = calloc (1, size);
  if (p != NULL)
    hk_slab.live++;
  return p;
}

static inline void kfree (const void *p)
{
  if (p == NULL)
    return;
  hk_slab.live--;
  free ((void *) p);
}

#endif /* HEGEL_CMAC_SLAB_H */
