/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/auxiliary_bus.h>: just the types the driver touches.
** The driver struct is kept (tests call probe/remove through it). */
#ifndef KSHIM_AUXILIARY_BUS_H
#define KSHIM_AUXILIARY_BUS_H
#include <kshim_base.h>

#define AUXILIARY_NAME_SIZE 40
struct auxiliary_device_id {
  char name[AUXILIARY_NAME_SIZE];
  unsigned long driver_data;
};
struct auxiliary_device {
  struct device dev;
  const char *name;
  u32 id;
};
struct auxiliary_driver {
  int (*probe) (struct auxiliary_device *adev, const struct auxiliary_device_id *id);
  void (*remove) (struct auxiliary_device *adev);
  const char *name;
  const struct auxiliary_device_id *id_table;
};
#define auxiliary_set_drvdata(adev, data) ((adev)->dev.driver_data = (data))
#define auxiliary_get_drvdata(adev)       ((adev)->dev.driver_data)
#define module_auxiliary_driver(drv) \
  static __attribute__((unused)) struct auxiliary_driver *kshim_the_driver = &(drv)
#endif
