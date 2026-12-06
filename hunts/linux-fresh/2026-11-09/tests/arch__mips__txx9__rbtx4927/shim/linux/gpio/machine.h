/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shim: gpiod lookup tables (fixed-size table instead of a flexible array). */
#ifndef SHIM_LINUX_GPIO_MACHINE_H
#define SHIM_LINUX_GPIO_MACHINE_H
#include <linux/types.h>
enum gpio_lookup_flags {
  GPIO_ACTIVE_HIGH = 0,
  GPIO_ACTIVE_LOW  = 1,
};
struct gpiod_lookup {
  const char * key;
  u16 chip_hwnum;
  const char * con_id;
  unsigned int idx;
  unsigned long flags;
};
#define SHIM_GPIOD_LOOKUP_MAX 4
struct gpiod_lookup_table {
  const char * dev_id;
  struct gpiod_lookup table[SHIM_GPIOD_LOOKUP_MAX];
};
#define GPIO_LOOKUP_IDX(_key, _chip_hwnum, _con_id, _idx, _flags) \
  { .key = _key, .chip_hwnum = _chip_hwnum, .con_id = _con_id, .idx = _idx, .flags = _flags }
#define GPIO_LOOKUP(_key, _chip_hwnum, _con_id, _flags) \
  GPIO_LOOKUP_IDX (_key, _chip_hwnum, _con_id, 0, _flags)
#define GPIO_LOOKUP_SINGLE(_name, _dev_id, _key, _chip_hwnum, _con_id, _flags) \
  static struct gpiod_lookup_table _name = { \
    .dev_id = _dev_id, \
    .table = { GPIO_LOOKUP (_key, _chip_hwnum, _con_id, _flags), { 0 } }, \
  }
void gpiod_add_lookup_table (struct gpiod_lookup_table * table);
#endif
