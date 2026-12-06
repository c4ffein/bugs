/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Minimal userspace stand-ins for what drivers/platform/x86/intel/telemetry
** (core.c, pltdrv.c, debugfs.c) needs from the kernel.  Every linux/... and
** asm/... header under shim/ includes this file (or forwards to the real
** kernel header after it).  The hardware side (P-Unit / SCU IPC, SSRAM,
** PMC GCR) is mocked in telem_harness.h; here are only declarations and
** hooks. */
#ifndef TELEM_KSHIM_H
#define TELEM_KSHIM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/types.h>
#include "hegel_c.h"

/* IS_ENABLED(CONFIG_X) is 1 only for the options listed here. */
#define IS_ENABLED(x) SHIM_EN_##x
#define SHIM_EN_CONFIG_INTEL_PUNIT_IPC 1
#define SHIM_EN_CONFIG_MFD_INTEL_PMC_BXT 1

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;
typedef unsigned long kernel_ulong_t;

#define __iomem
#define __user
#define __force
#define __init
#define __exit
#define likely(x)   __builtin_expect (!!(x), 1)
#define unlikely(x) __builtin_expect (!!(x), 0)
#define BIT(n) (1UL << (n))
#define BITS_PER_BYTE 8
#ifndef ARRAY_SIZE
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#endif

#define EINVAL 22
#define EBUSY 16
#define ENOMEM 12
#define ENODEV 19
#define EFAULT 14
#define EIO 5
#define ERANGE 34
#define EPROBE_DEFER 517
#define ENOTSUPP 524

#define MAX_ERRNO 4095
#define IS_ERR_VALUE(x) ((unsigned long) (void *) (x) >= (unsigned long) -MAX_ERRNO)
static inline bool IS_ERR (const void * p) { return IS_ERR_VALUE ((unsigned long) p); }
static inline long PTR_ERR (const void * p) { return (long) p; }
static inline void * ERR_PTR (long e) { return (void *) e; }

/* ---- printk ---- */
static int shim_pr_err_count;
#define pr_fmt(fmt) fmt
#define pr_err(...)  (shim_pr_err_count++, (void) 0)
#define pr_info(...) ((void) 0)
#define pr_warn(...) ((void) 0)

/* ---- module glue ---- */
#define MODULE_LICENSE(x)
#define MODULE_AUTHOR(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_VERSION(x)
#define MODULE_DEVICE_TABLE(type, name)
#define EXPORT_SYMBOL(x)
#define EXPORT_SYMBOL_GPL(x)
#define THIS_MODULE ((struct module *) 0)
#define module_init(fn) \
  static int (*SHIM_CAT (shim_init_, __COUNTER__)) (void) __attribute__ ((unused)) = fn;
#define module_exit(fn) \
  static void (*SHIM_CAT (shim_exit_, __COUNTER__)) (void) __attribute__ ((unused)) = fn;
#define device_initcall(fn) module_init (fn)
#define late_initcall(fn) module_init (fn)
#define SHIM_CAT_(a, b) a##b
#define SHIM_CAT(a, b) SHIM_CAT_ (a, b)

/* ---- locks: counted, so tests can check lock balance ---- */
struct mutex { int held; int inited; };
typedef struct { int dummy; } spinlock_t;
static int shim_mutex_imbalance;    /* lock without unlock, or unlock unheld */
static inline void mutex_init (struct mutex * m) { m->held = 0; m->inited = 1; }
static inline void mutex_lock (struct mutex * m)
{
  if (m->held) shim_mutex_imbalance++;   /* would deadlock */
  m->held = 1;
}
static inline void mutex_unlock (struct mutex * m)
{
  if (!m->held) shim_mutex_imbalance++;
  m->held = 0;
}

/* ---- devices ---- */
struct module;
struct dentry { int dummy; };
struct resource { u64 start, end; const char * name; unsigned long flags; };
struct device { struct device * parent; void * driver_data; const char * name; };
struct platform_device { struct device dev; };
struct device_driver { const char * name; };
struct platform_driver {
  int  (*probe) (struct platform_device *);
  void (*remove) (struct platform_device *);
  struct device_driver driver;
};
static inline void * dev_get_drvdata (const struct device * d) { return d->driver_data; }
#define dev_err(dev, ...) (shim_pr_err_count++, (void) 0)
static inline const char * dev_name (const struct device * d) { return d->name ? d->name : ""; }
static inline const char * dev_driver_string (const struct device * d) { (void) d; return ""; }
static inline int platform_driver_register (struct platform_driver * d) { (void) d; return 0; }
static inline void platform_driver_unregister (struct platform_driver * d) { (void) d; }
void * devm_platform_ioremap_resource (struct platform_device * pdev, unsigned int index);
struct intel_scu_ipc_dev;
struct intel_scu_ipc_dev * devm_intel_scu_ipc_dev_get (struct device * dev);

/* ---- MMIO: readq through a hook (the harness models the SSRAM) ---- */
u64 shim_readq (const volatile void * addr);
static inline u64 readq (const volatile void * addr) { return shim_readq (addr); }

/* ---- x86 cpu matching ---- */
struct x86_cpu_id { u32 vfm; kernel_ulong_t driver_data; };
#define X86_MATCH_VFM(v, data) { .vfm = (v), .driver_data = (kernel_ulong_t) (data) }
#define INTEL_ATOM_GOLDMONT      0x065C
#define INTEL_ATOM_GOLDMONT_PLUS 0x067A
static u32 shim_cpu_vfm = INTEL_ATOM_GOLDMONT;
static inline const struct x86_cpu_id * x86_match_cpu (const struct x86_cpu_id * t)
{
  for (; t->vfm; t++)
    if (t->vfm == shim_cpu_vfm) return t;
  return NULL;
}

/* ---- seq_file / debugfs / fs ---- */
struct seq_file { char * buf; size_t size, count; bool overflow; };
static inline void seq_puts (struct seq_file * s, const char * str)
{
  size_t n = strlen (str);
  if (s->count + n + 1 > s->size) { s->overflow = true; return; }
  memcpy (s->buf + s->count, str, n + 1);
  s->count += n;
}
__attribute__ ((format (printf, 2, 3)))
static inline void seq_printf (struct seq_file * s, const char * fmt, ...)
{
  va_list ap;
  int n;
  if (s->count >= s->size) { s->overflow = true; return; }
  va_start (ap, fmt);
  n = vsnprintf (s->buf + s->count, s->size - s->count, fmt, ap);
  va_end (ap);
  if (n < 0 || (size_t) n >= s->size - s->count) { s->overflow = true; s->count = s->size; return; }
  s->count += (size_t) n;
}
struct inode { void * i_private; };
struct file { void * private_data; };
struct file_operations {
  struct module * owner;
  int     (*open) (struct inode *, struct file *);
  ssize_t (*read) (struct file *, char __user *, size_t, loff_t *);
  ssize_t (*write) (struct file *, const char __user *, size_t, loff_t *);
  loff_t  (*llseek) (struct file *, loff_t, int);
  int     (*release) (struct inode *, struct file *);
};
static inline ssize_t seq_read (struct file * f, char * b, size_t n, loff_t * p)
{ (void) f; (void) b; (void) n; (void) p; return 0; }
static inline loff_t seq_lseek (struct file * f, loff_t o, int w) { (void) f; (void) w; return o; }
static inline int single_release (struct inode * i, struct file * f) { (void) i; (void) f; return 0; }
static inline int single_open (struct file * f, int (*show) (struct seq_file *, void *), void * d)
{ (void) f; (void) show; (void) d; return 0; }
#define DEFINE_SHOW_ATTRIBUTE(__name) \
  static const struct file_operations __name##_fops __attribute__ ((unused)) = { \
    .read = seq_read, .llseek = seq_lseek, .release = single_release }
#define DEFINE_DEBUGFS_ATTRIBUTE(__fops, __get, __set, __fmt) \
  static int (*SHIM_CAT (__fops, _get_fn)) (void *, u64 *) __attribute__ ((unused)) = __get; \
  static const struct file_operations __fops __attribute__ ((unused)) = { .llseek = seq_lseek }
#ifndef S_IFREG
#define S_IFREG 0100000
#endif
#define S_IRUGO 0444
static struct dentry shim_dentry;
static inline struct dentry * debugfs_create_dir (const char * n, struct dentry * p)
{ (void) n; (void) p; return &shim_dentry; }
static inline struct dentry * debugfs_create_file (const char * n, unsigned int mode,
                                                   struct dentry * p, void * d,
                                                   const struct file_operations * f)
{ (void) n; (void) mode; (void) p; (void) d; (void) f; return &shim_dentry; }
static inline void debugfs_remove_recursive (struct dentry * d) { (void) d; }

/* kstrtou32_from_user: kernel semantics (base 0: 0x / 0 prefixes; one
** trailing newline allowed; -EINVAL on junk, -ERANGE on overflow). */
static inline int kstrtou32_from_user (const char __user * s, size_t count, unsigned int base,
                                       u32 * res)
{
  char buf[64];
  char * end;
  unsigned long long v;
  if (count == 0 || count >= sizeof buf) return -EINVAL;
  memcpy (buf, s, count);
  buf[count] = 0;
  if (buf[count - 1] == '\n') buf[--count] = 0;
  if (count == 0 || buf[0] == '-' || buf[0] == '+' || buf[0] == ' ') return -EINVAL;
  end = NULL;
  v = strtoull (buf, &end, (int) base);
  if (end == buf || *end != 0) return -EINVAL;
  if (v > 0xffffffffULL) return -ERANGE;
  *res = (u32) v;
  return 0;
}

/* ---- PCI (no devices) ---- */
struct pci_dev { u16 vendor, device; u8 pm_cap; struct device dev; };
#define PCI_PM_CTRL 4
#define PCI_PM_CTRL_STATE_MASK 0x0003
#define PCI_D3hot 3
static inline struct pci_dev * shim_pci_next (struct pci_dev * d) { (void) d; return NULL; }
#define for_each_pci_dev(d) while (((d) = shim_pci_next (d)) != NULL)
static inline int pci_read_config_word (struct pci_dev * d, int where, u16 * v)
{ (void) d; (void) where; *v = 0; return 0; }

/* ---- PM notifier ---- */
#define PM_SUSPEND_PREPARE 0x0003
#define PM_POST_SUSPEND    0x0004
#define NOTIFY_DONE 0x0000
#define NOTIFY_OK   0x0001
struct notifier_block {
  int (*notifier_call) (struct notifier_block *, unsigned long, void *);
};
static struct notifier_block * shim_pm_notifier;
static inline int register_pm_notifier (struct notifier_block * nb) { shim_pm_notifier = nb; return 0; }
static inline int unregister_pm_notifier (struct notifier_block * nb)
{ if (shim_pm_notifier == nb) shim_pm_notifier = NULL; return 0; }

#endif /* TELEM_KSHIM_H */
