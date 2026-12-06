/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* A flat array standing in for the radix tree: indices < UR_RT_SLOTS. */
#ifndef UR_SHIM_RADIX_TREE_H
#define UR_SHIM_RADIX_TREE_H
#include <linux/types.h>
#define UR_RT_SLOTS 256
struct radix_tree_root { void *slot[UR_RT_SLOTS]; };
static inline void *radix_tree_lookup (const struct radix_tree_root *r, unsigned long i)
{
  return i < UR_RT_SLOTS ? r->slot[i] : NULL;
}
static inline int radix_tree_insert (struct radix_tree_root *r, unsigned long i, void *p)
{
  if (i >= UR_RT_SLOTS) return -12;
  if (r->slot[i]) return -17;
  r->slot[i] = p;
  return 0;
}
#endif
