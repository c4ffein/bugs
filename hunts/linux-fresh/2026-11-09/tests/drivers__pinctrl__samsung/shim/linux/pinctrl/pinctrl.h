/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Stand-in for <linux/pinctrl/pinctrl.h>: descriptor, ops table and GPIO
** range types; the core entry points are no-ops.  pinctrl_dev_get_drvdata
** is a macro so it can reach into struct pinctrl_dev, which the driver gets
** from drivers/pinctrl/core.h after this header. */
#ifndef KSHIM_LINUX_PINCTRL_PINCTRL_H
#define KSHIM_LINUX_PINCTRL_PINCTRL_H
#include <kshim.h>
#include <linux/pinctrl/machine.h>

struct pinctrl_dev;
struct gpio_chip;
struct pinmux_ops;
struct pinconf_ops;

struct pinctrl_pin_desc {
  unsigned int number;
  const char *name;
  void *drv_data;
};

struct pinctrl_gpio_range {
  struct list_head node;
  const char *name;
  unsigned int id;
  unsigned int base;
  unsigned int pin_base;
  unsigned int npins;
  const unsigned int *pins;
  struct gpio_chip *gc;
};

struct pinctrl_ops {
  int (*get_groups_count) (struct pinctrl_dev *pctldev);
  const char *(*get_group_name) (struct pinctrl_dev *pctldev, unsigned int selector);
  int (*get_group_pins) (struct pinctrl_dev *pctldev, unsigned int selector,
                         const unsigned int **pins, unsigned int *num_pins);
  void (*pin_dbg_show) (struct pinctrl_dev *pctldev, struct seq_file *s,
                        unsigned int offset);
  int (*dt_node_to_map) (struct pinctrl_dev *pctldev, struct device_node *np_config,
                         struct pinctrl_map **map, unsigned int *num_maps);
  void (*dt_free_map) (struct pinctrl_dev *pctldev, struct pinctrl_map *map,
                       unsigned int num_maps);
};

struct pinctrl_desc {
  const char *name;
  const struct pinctrl_pin_desc *pins;
  unsigned int npins;
  const struct pinctrl_ops *pctlops;
  const struct pinmux_ops *pmxops;
  const struct pinconf_ops *confops;
  struct module *owner;
};

#define pinctrl_dev_get_drvdata(pctldev) ((pctldev)->driver_data)
#define pinctrl_add_gpio_range(pctldev, range) do { (void)(pctldev); (void)(range); } while (0)
#define pinctrl_remove_gpio_range(pctldev, range) do { (void)(pctldev); (void)(range); } while (0)
#define devm_pinctrl_register_and_init(dev, desc, data, out) \
  ((void)(dev), (void)(desc), (void)(data), (void)(out), -ENODEV)
#define pinctrl_enable(pctldev) ((void)(pctldev), 0)
#endif
