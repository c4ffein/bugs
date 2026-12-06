/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
#ifndef SHIM_LINUX_LEDS_H
#define SHIM_LINUX_LEDS_H
struct gpio_desc;
struct gpio_led {
  const char * name;
  const char * default_trigger;
  unsigned retain_state_suspended : 1;
  unsigned panic_indicator : 1;
  unsigned default_state : 2;
  unsigned retain_state_shutdown : 1;
  struct gpio_desc * gpiod;
};
struct gpio_led_platform_data {
  int num_leds;
  const struct gpio_led * leds;
};
#endif
