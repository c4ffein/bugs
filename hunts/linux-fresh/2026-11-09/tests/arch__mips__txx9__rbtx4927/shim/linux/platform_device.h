/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shim: platform devices; the test records registrations. */
#ifndef SHIM_LINUX_PLATFORM_DEVICE_H
#define SHIM_LINUX_PLATFORM_DEVICE_H
#include <linux/ioport.h>
struct device {
  void * platform_data;
  const char * init_name;
};
struct platform_device {
  const char * name;
  int id;
  struct device dev;
};
static inline const char * dev_name (const struct device * dev) { return dev->init_name; }
struct platform_device * platform_device_register_simple (const char * name, int id,
                                                          const struct resource * res,
                                                          unsigned int num);
struct platform_device * platform_device_alloc (const char * name, int id);
int  platform_device_add (struct platform_device * pdev);
void platform_device_put (struct platform_device * pdev);
#endif
