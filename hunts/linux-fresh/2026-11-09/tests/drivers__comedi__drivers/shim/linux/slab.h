/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shim: kernel allocators over calloc, with failure injection: when
** shim_alloc_fail_at is N > 0 the N-th allocation from now returns NULL. */
#ifndef SHIM_LINUX_SLAB_H
#define SHIM_LINUX_SLAB_H
#include <stdlib.h>
#include <linux/types.h>
#define GFP_KERNEL 0
static int shim_alloc_fail_at;
static int shim_alloc_calls;
static inline void * shim_kzalloc (size_t size)
{
  shim_alloc_calls++;
  if (shim_alloc_fail_at > 0 && --shim_alloc_fail_at == 0)
    return NULL;
  return calloc (1, size ? size : 1);
}
#define kzalloc(size, gfp)       shim_kzalloc (size)
#define kzalloc_obj(P, ...)      shim_kzalloc (sizeof (P))
#define kfree(p)                 free ((void *) (p))
#endif
