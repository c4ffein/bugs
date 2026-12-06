/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Stand-in for <linux/radix-tree.h>: drivers/pinctrl/core.h's pin_desc_get
** needs a lookup; nothing is ever stored. */
#ifndef KSHIM_LINUX_RADIX_TREE_H
#define KSHIM_LINUX_RADIX_TREE_H
#include <kshim.h>
static inline void *radix_tree_lookup (const struct radix_tree_root *r, unsigned long i)
{
  (void)r; (void)i;
  return NULL;
}
#endif
