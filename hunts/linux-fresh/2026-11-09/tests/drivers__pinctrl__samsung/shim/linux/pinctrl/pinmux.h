/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Stand-in for <linux/pinctrl/pinmux.h>. */
#ifndef KSHIM_LINUX_PINCTRL_PINMUX_H
#define KSHIM_LINUX_PINCTRL_PINMUX_H
#include <linux/pinctrl/pinctrl.h>

struct pinmux_ops {
  int (*get_functions_count) (struct pinctrl_dev *pctldev);
  const char *(*get_function_name) (struct pinctrl_dev *pctldev, unsigned int selector);
  int (*get_function_groups) (struct pinctrl_dev *pctldev, unsigned int selector,
                              const char * const **groups, unsigned int *num_groups);
  int (*set_mux) (struct pinctrl_dev *pctldev, unsigned int func_selector,
                  unsigned int group_selector);
};
#endif
