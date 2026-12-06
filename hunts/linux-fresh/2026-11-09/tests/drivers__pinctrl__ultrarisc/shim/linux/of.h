/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
#ifndef UR_SHIM_OF_H
#define UR_SHIM_OF_H
#include <linux/types.h>
struct device_node;
struct of_device_id {
  char name[32];
  char type[32];
  char compatible[128];
  const void *data;
};
#endif
