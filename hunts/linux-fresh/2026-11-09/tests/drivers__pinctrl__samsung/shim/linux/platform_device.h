/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Stand-in for <linux/platform_device.h> (and the bits of <linux/pm.h> the
** driver uses): a platform device is just its struct device; it has no
** resources and no IRQ. */
#ifndef KSHIM_LINUX_PLATFORM_DEVICE_H
#define KSHIM_LINUX_PLATFORM_DEVICE_H
#include <kshim.h>
#include <linux/of.h>

struct platform_device {
  struct device dev;
};

struct dev_pm_ops {
  int (*suspend_late) (struct device *dev);
  int (*resume_early) (struct device *dev);
};
#define SET_LATE_SYSTEM_SLEEP_PM_OPS(s, r) .suspend_late = (s), .resume_early = (r),

struct device_driver {
  const char *name;
  const struct of_device_id *of_match_table;
  bool suppress_bind_attrs;
  const struct dev_pm_ops *pm;
};
struct platform_driver {
  int (*probe) (struct platform_device *pdev);
  struct device_driver driver;
};

#define platform_get_resource(pdev, type, n) ((void)(pdev), (struct resource *)NULL)
#define platform_get_irq_optional(pdev, n) ((void)(pdev), -ENXIO)
#define platform_set_drvdata(pdev, d) ((pdev)->dev.driver_data = (d))
#define platform_driver_register(drv) ((void)(drv), 0)
#define devm_ioremap(dev, start, size) ((void)(dev), (void __iomem *)NULL)
#define postcore_initcall(fn) \
  static int (*const kshim_initcall_##fn) (void) __attribute__((unused)) = fn
#endif
