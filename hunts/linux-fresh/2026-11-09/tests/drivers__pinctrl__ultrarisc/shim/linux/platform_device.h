/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
#ifndef UR_SHIM_PLATFORM_DEVICE_H
#define UR_SHIM_PLATFORM_DEVICE_H
#include <linux/types.h>
#include <linux/of.h>
struct device {
  const char *init_name;
  void *driver_data;
};
struct platform_device {
  const char *name;
  struct device dev;
};
struct platform_driver {
  int (*probe) (struct platform_device *);
  struct {
    const char *name;
    const struct of_device_id *of_match_table;
  } driver;
};
#define MAX_ERRNO 4095
#define IS_ERR(p)   ((unsigned long)(p) >= (unsigned long)-MAX_ERRNO)
#define PTR_ERR(p)  ((long)(p))
#define ERR_PTR(e)  ((void *)(long)(e))
static inline const char *dev_name (const struct device *d) { return d->init_name; }
static inline void platform_set_drvdata (struct platform_device *p, void *d)
{
  p->dev.driver_data = d;
}
#define dev_err(dev, ...) ((void)(dev), fprintf (stderr, __VA_ARGS__))
#define dev_err_probe(dev, err, ...) ((void)(dev), (err))
/* devm allocations: the harness frees nothing; each case is its own process. */
#define devm_kzalloc_obj(dev, obj, ...) ((typeof(obj) *)calloc (1, sizeof (obj)))
void __iomem *devm_platform_ioremap_resource (struct platform_device *pdev, unsigned int idx);
#endif
