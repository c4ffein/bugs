/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shim: allocators over calloc; shim_alloc_fail_at = N > 0 fails the N-th. */
#ifndef SHIM_LINUX_SLAB_H
#define SHIM_LINUX_SLAB_H
#include <stdlib.h>
#include <linux/types.h>
#define GFP_KERNEL 0
static int shim_alloc_fail_at;
static int shim_alloc_calls, shim_free_calls;
static inline void * shim_kzalloc (size_t size)
{
  shim_alloc_calls++;
  if (shim_alloc_fail_at > 0 && --shim_alloc_fail_at == 0)
    return NULL;
  return calloc (1, size ? size : 1);
}
static inline void shim_kfree (const void * p) { if (p) shim_free_calls++; free ((void *) p); }
#define kzalloc(size, gfp)  shim_kzalloc (size)
#define kzalloc_obj(P, ...) shim_kzalloc (sizeof (P))
#define kfree(p)            shim_kfree (p)
#endif
