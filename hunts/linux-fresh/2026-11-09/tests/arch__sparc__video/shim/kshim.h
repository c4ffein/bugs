/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The few kernel declarations arch/sparc/video/video-common.c needs. */
#ifndef KSHIM_H
#define KSHIM_H

#include <stdbool.h>
#include <stddef.h>

struct device_node { const char *name; };
struct device { struct device_node *of_node; void *driver_data; };

/* kernel/printk/printk.c and arch/sparc/kernel/prom_common.c own these;
** the test defines them. */
extern int console_set_on_cmdline;
extern struct device_node *of_console_device;

bool video_is_primary_device (struct device *dev);

#define EXPORT_SYMBOL(sym)      extern int kshim_export_dummy
#define MODULE_DESCRIPTION(s)   extern int kshim_export_dummy
#define MODULE_LICENSE(s)       extern int kshim_export_dummy

#endif /* KSHIM_H */
