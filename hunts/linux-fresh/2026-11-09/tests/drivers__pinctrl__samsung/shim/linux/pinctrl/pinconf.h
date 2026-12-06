/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Stand-in for <linux/pinctrl/pinconf.h> plus the generic-config packing
** helpers (<linux/pinctrl/pinconf-generic.h>) the driver's gpio_set_config
** uses.  The enum values are ours; only the names matter. */
#ifndef KSHIM_LINUX_PINCTRL_PINCONF_H
#define KSHIM_LINUX_PINCTRL_PINCONF_H
#include <linux/pinctrl/pinctrl.h>

struct pinconf_ops {
  int (*pin_config_get) (struct pinctrl_dev *pctldev, unsigned int pin,
                         unsigned long *config);
  int (*pin_config_set) (struct pinctrl_dev *pctldev, unsigned int pin,
                         unsigned long *configs, unsigned int num_configs);
  int (*pin_config_group_get) (struct pinctrl_dev *pctldev, unsigned int selector,
                               unsigned long *config);
  int (*pin_config_group_set) (struct pinctrl_dev *pctldev, unsigned int selector,
                               unsigned long *configs, unsigned int num_configs);
};

enum pin_config_param {
  PIN_CONFIG_BIAS_BUS_HOLD,
  PIN_CONFIG_BIAS_DISABLE,
  PIN_CONFIG_BIAS_HIGH_IMPEDANCE,
  PIN_CONFIG_BIAS_PULL_DOWN,
  PIN_CONFIG_BIAS_PULL_PIN_DEFAULT,
  PIN_CONFIG_BIAS_PULL_UP,
  PIN_CONFIG_DRIVE_OPEN_DRAIN,
  PIN_CONFIG_DRIVE_STRENGTH,
};
static inline enum pin_config_param pinconf_to_config_param (unsigned long config)
{
  return (enum pin_config_param)(config & 0xffUL);
}
static inline unsigned long pinconf_to_config_packed (enum pin_config_param p, u32 arg)
{
  return ((unsigned long)arg << 8) | (unsigned long)p;
}
#endif
