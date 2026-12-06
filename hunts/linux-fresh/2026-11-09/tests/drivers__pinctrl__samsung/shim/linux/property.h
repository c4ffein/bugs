/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Stand-in for <linux/property.h>: no firmware nodes. */
#ifndef KSHIM_LINUX_PROPERTY_H
#define KSHIM_LINUX_PROPERTY_H
#include <kshim.h>
#define fwnode_handle_put(fw) do { (void)(fw); } while (0)
#define fwnode_property_present(fw, name) ((void)(fw), false)
#endif
