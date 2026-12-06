/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Stand-in for <linux/of.h>: an empty device tree.  Every lookup reports the
** property missing (-EINVAL) and every iterator runs zero times; the tests
** build the driver's data structures directly instead of through DT. */
#ifndef KSHIM_LINUX_OF_H
#define KSHIM_LINUX_OF_H
#include <kshim.h>

struct of_device_id {
  char compatible[128];
  const void *data;
};

#define of_property_read_u32(np, name, out) ((void)(np), (void)(out), -EINVAL)
#define of_property_count_strings(np, name) ((void)(np), -EINVAL)
#define of_property_read_string_index(np, name, i, out) ((void)(np), (void)(out), -EINVAL)
#define of_property_present(np, name) ((void)(np), false)
#define of_get_child_count(np) ((void)(np), 0)
#define of_alias_get_id(np, stem) ((void)(np), -ENODEV)
#define of_node_name_eq(np, name) ((void)(np), false)
#define of_device_get_match_data(dev) ((void)(dev), (const void *)NULL)
#define to_of_node(fw) ((void)(fw), (struct device_node *)NULL)
#define of_property_for_each_string(np, name, prop, s) \
  for ((prop) = NULL, (s) = NULL; (s); )
#define for_each_child_of_node(parent, child) \
  for ((child) = NULL; (child); )
#define for_each_child_of_node_scoped(parent, child) \
  for (struct device_node *child = NULL; child; )
#endif
