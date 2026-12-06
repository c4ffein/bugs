/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Stand-in for <linux/pinctrl/machine.h>: the mapping table entry. */
#ifndef KSHIM_LINUX_PINCTRL_MACHINE_H
#define KSHIM_LINUX_PINCTRL_MACHINE_H
#include <kshim.h>

enum pinctrl_map_type {
  PIN_MAP_TYPE_INVALID,
  PIN_MAP_TYPE_DUMMY_STATE,
  PIN_MAP_TYPE_MUX_GROUP,
  PIN_MAP_TYPE_CONFIGS_PIN,
  PIN_MAP_TYPE_CONFIGS_GROUP,
};
struct pinctrl_map_mux {
  const char *group;
  const char *function;
};
struct pinctrl_map_configs {
  const char *group_or_pin;
  unsigned long *configs;
  unsigned int num_configs;
};
struct pinctrl_map {
  const char *dev_name;
  const char *name;
  enum pinctrl_map_type type;
  const char *ctrl_dev_name;
  union {
    struct pinctrl_map_mux mux;
    struct pinctrl_map_configs configs;
  } data;
};
#endif
