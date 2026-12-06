/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shim: the gpiod consumer calls setup.c makes. */
#ifndef SHIM_LINUX_GPIO_H
#define SHIM_LINUX_GPIO_H
#include <linux/types.h>
#include <linux/err.h>
struct device;
struct gpio_desc;
enum gpiod_flags {
  GPIOD_ASIS = 0,
  GPIOD_IN = 1,
  GPIOD_OUT_LOW = 3,
  GPIOD_OUT_HIGH = 7,
};
struct gpio_desc * gpiod_get (struct device * dev, const char * con_id, enum gpiod_flags flags);
void gpiod_put (struct gpio_desc * desc);
#endif
