/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Stand-in for <linux/gpio/driver.h>: a gpio_chip with the callbacks the
** samsung driver fills in; gpiochip_get_data returns gc->data, which the
** test sets to the bank (as devm_gpiochip_add_data(..., bank) would). */
#ifndef KSHIM_LINUX_GPIO_DRIVER_H
#define KSHIM_LINUX_GPIO_DRIVER_H
#include <kshim.h>

struct gpio_chip {
  const char *label;
  struct device *parent;
  struct fwnode_handle *fwnode;
  struct module *owner;
  int (*request) (struct gpio_chip *gc, unsigned int offset);
  void (*free) (struct gpio_chip *gc, unsigned int offset);
  int (*get) (struct gpio_chip *gc, unsigned int offset);
  int (*set) (struct gpio_chip *gc, unsigned int offset, int value);
  int (*direction_input) (struct gpio_chip *gc, unsigned int offset);
  int (*direction_output) (struct gpio_chip *gc, unsigned int offset, int value);
  int (*to_irq) (struct gpio_chip *gc, unsigned int offset);
  int (*add_pin_ranges) (struct gpio_chip *gc);
  int (*set_config) (struct gpio_chip *gc, unsigned int offset, unsigned long config);
  int base;
  u16 ngpio;
  void *data;
};

static inline int gpiochip_generic_request (struct gpio_chip *gc, unsigned int offset)
{
  (void)gc; (void)offset;
  return 0;
}
static inline void gpiochip_generic_free (struct gpio_chip *gc, unsigned int offset)
{
  (void)gc; (void)offset;
}
#define gpiochip_get_data(gc) ((gc)->data)
#define devm_gpiochip_add_data(dev, gc, d) ((void)(dev), (gc)->data = (d), 0)
#define for_each_gpiochip_node(dev, child) for ((child) = NULL; (child); )
#endif
