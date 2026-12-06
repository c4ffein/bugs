/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Stand-in for <linux/slab.h>: kmalloc (n) is malloc (n) of exactly n bytes
** (ASan sees a one-byte overrun), kzalloc is calloc, GFP flags are ignored.
** Allocations are counted so a test can check for leaks, and one chosen
** allocation attempt can be made to fail (hunt_fail_at).
**
** kmalloc_obj / kzalloc_obj mirror include/linux/slab.h: they take a type
** or a variable and return a pointer to that type.
*/
#ifndef HUNT_SHIM_LINUX_SLAB_H
#define HUNT_SHIM_LINUX_SLAB_H

#include <stddef.h>
#include <stdlib.h>

static long hunt_live_allocs;      /* allocated and not yet kfree'd */
static long hunt_alloc_seq;        /* allocation attempts so far */
static long hunt_fail_at = -1;     /* the attempt (0-based) that fails; -1: none */

static inline void *hunt_alloc (size_t size, int zero)
{
  void *p;

  if (hunt_alloc_seq++ == hunt_fail_at)
    return NULL;
  p = zero ? calloc (1, size) : malloc (size);
  if (!p)
    abort ();                      /* the host ran out of memory: not a verdict */
  hunt_live_allocs++;
  return p;
}

static inline void kfree (const void *p)
{
  if (!p)
    return;
  hunt_live_allocs--;
  free ((void *) p);
}

#define kmalloc(size, gfp)  hunt_alloc ((size), 0)
#define kzalloc(size, gfp)  hunt_alloc ((size), 1)

#define kmalloc_obj(VAR_OR_TYPE, gfp) \
  ((typeof (VAR_OR_TYPE) *) hunt_alloc (sizeof (typeof (VAR_OR_TYPE)), 0))
#define kzalloc_obj(VAR_OR_TYPE, gfp) \
  ((typeof (VAR_OR_TYPE) *) hunt_alloc (sizeof (typeof (VAR_OR_TYPE)), 1))

#endif /* HUNT_SHIM_LINUX_SLAB_H */
