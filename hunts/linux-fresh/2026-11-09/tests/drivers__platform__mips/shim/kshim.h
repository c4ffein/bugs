/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Userspace stand-ins for the kernel and MIPS/Loongson headers that
** drivers/platform/mips/{cpu_hwmon,rs780e-acpi,ls2k-reset}.c include.
** Every shim/<path>.h just includes this file.  The fake hardware
** (CSR, chip temperature registers, x86-style port space, MMIO window)
** lives here as plain globals the tests set before calling the driver. */
#ifndef KSHIM_H
#define KSHIM_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/types.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef unsigned short umode_t;
typedef u64 resource_size_t;

#define __init
#define __exit
#define __iomem
#define __packed __attribute__((packed))
#define module_init(fn)
#define module_exit(fn)
#define arch_initcall(fn)
#define builtin_platform_driver(drv)
#define MODULE_AUTHOR(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_LICENSE(x)
#define EXPORT_SYMBOL(x)
#define EXPORT_SYMBOL_GPL(x)

#define ENODEV 19
#define ENOMEM 12
#define EBUSY  16
#define EIO     5

#define BIT(n) (1UL << (n))
#define GENMASK(h, l) (((~0UL) - (1UL << (l)) + 1) & (~0UL >> (63 - (h))))

#define __stringify_1(x) #x
#define __stringify(x) __stringify_1(x)

#define container_of(ptr, type, member) \
  ((type *)((char *)(ptr) - offsetof(type, member)))

static inline int kshim_printk (const char *fmt, ...) { (void)fmt; return 0; }
#define pr_info(...)  kshim_printk (__VA_ARGS__)
#define pr_err(...)   kshim_printk (__VA_ARGS__)
#define pr_emerg(...) kshim_printk (__VA_ARGS__)
#define pr_warn(...)  kshim_printk (__VA_ARGS__)

/* ---- err.h ---- */
#define MAX_ERRNO 4095
static inline void *ERR_PTR (long error) { return (void *)error; }
static inline long PTR_ERR (const void *ptr) { return (long)ptr; }
static inline bool IS_ERR (const void *ptr)
{
  return (unsigned long)ptr >= (unsigned long)-MAX_ERRNO;
}

/* ---- device model / sysfs / hwmon ---- */
struct device { int dummy; };
struct kobject { int dummy; };
struct attribute { const char *name; umode_t mode; };
struct device_attribute {
  struct attribute attr;
  ssize_t (*show) (struct device *dev, struct device_attribute *attr, char *buf);
  ssize_t (*store) (struct device *dev, struct device_attribute *attr,
                    const char *buf, size_t count);
};
#define __ATTR(_name, _mode, _show, _store) { \
  .attr = { .name = __stringify (_name), .mode = (_mode) }, \
  .show = (_show), .store = (_store) }

struct attribute_group {
  const char *name;
  umode_t (*is_visible) (struct kobject *kobj, struct attribute *attr, int n);
  struct attribute **attrs;
};

struct sensor_device_attribute {
  struct device_attribute dev_attr;
  int index;
};
#define to_sensor_dev_attr(_dev_attr) \
  container_of (_dev_attr, struct sensor_device_attribute, dev_attr)
#define SENSOR_ATTR(_name, _mode, _show, _store, _index) \
  { .dev_attr = __ATTR (_name, _mode, _show, _store), .index = (_index) }
#define SENSOR_DEVICE_ATTR(_name, _mode, _show, _store, _index) \
  struct sensor_device_attribute sensor_dev_attr_##_name = \
    SENSOR_ATTR (_name, _mode, _show, _store, _index)

/* hwmon registration: records what the driver registered. */
static struct device kshim_hwmon_dev;
static long kshim_hwmon_err;               /* non-zero: registration fails with it */
static int kshim_hwmon_registered;
static int kshim_hwmon_unregistered;
static const struct attribute_group **kshim_hwmon_groups;
static struct device *kshim_hwmon_unregistered_dev;

static inline struct device *
hwmon_device_register_with_groups (struct device *dev, const char *name, void *drvdata,
                                   const struct attribute_group **groups)
{
  (void)dev; (void)name; (void)drvdata;
  if (kshim_hwmon_err)
    return ERR_PTR (kshim_hwmon_err);
  kshim_hwmon_registered++;
  kshim_hwmon_groups = groups;
  return &kshim_hwmon_dev;
}

static inline void hwmon_device_unregister (struct device *dev)
{
  kshim_hwmon_unregistered++;
  kshim_hwmon_unregistered_dev = dev;
}

/* ---- workqueue / jiffies / reboot ---- */
struct work_struct { void (*func) (struct work_struct *work); };
struct delayed_work { struct work_struct work; };
#define INIT_DEFERRABLE_WORK(_w, _f) ((_w)->work.func = (_f))
static int kshim_sched_count;
static unsigned long kshim_sched_last_delay;
static int kshim_cancel_count;
static int kshim_poweroff_count;
static inline bool schedule_delayed_work (struct delayed_work *dw, unsigned long delay)
{
  (void)dw;
  kshim_sched_count++;
  kshim_sched_last_delay = delay;
  return true;
}
static inline bool cancel_delayed_work_sync (struct delayed_work *dw)
{
  (void)dw;
  kshim_cancel_count++;
  return true;
}
static inline unsigned long msecs_to_jiffies (unsigned int m) { return m; }
static inline void orderly_poweroff (bool force) { (void)force; kshim_poweroff_count++; }

/* ---- MIPS PRId (asm/cpu.h values) ---- */
#define PRID_REV_MASK            0x00ff
#define PRID_REV_LOONGSON3A_R1   0x0005
#define PRID_REV_LOONGSON3B_R1   0x0006
#define PRID_REV_LOONGSON3B_R2   0x0007
#define PRID_REV_LOONGSON3A_R2_0 0x0008
#define PRID_REV_LOONGSON3A_R3_0 0x0009
#define PRID_REV_LOONGSON3A_R2_1 0x000c
#define PRID_REV_LOONGSON3A_R3_1 0x000d
static u32 kshim_prid;
static inline u32 read_c0_prid (void) { return kshim_prid; }

/* ---- Loongson CSR (loongson_regs.h) ---- */
#define LOONGSON_CSR_FEATURES 0x8
#define LOONGSON_CSRF_TEMP    BIT(0)
#define LOONGSON_CSR_CPUTEMP  0x428
static bool kshim_has_csr;
static u32 kshim_csr_features;
static u32 kshim_csr_cputemp;
static int kshim_csr_bad_reads;            /* reads of a CSR the fake doesn't model */
static int kshim_csr_reads;
static inline bool cpu_has_csr (void) { return kshim_has_csr; }
static inline u32 csr_readl (u32 reg)
{
  kshim_csr_reads++;
  if (reg == LOONGSON_CSR_FEATURES)
    return kshim_csr_features;
  if (reg == LOONGSON_CSR_CPUTEMP)
    return kshim_csr_cputemp;
  kshim_csr_bad_reads++;
  return 0;
}

/* ---- loongson.h ---- */
enum loongson_cpu_type {
  Legacy_2E = 0x0, Legacy_2F = 0x1, Legacy_3A = 0x2, Legacy_3B = 0x3,
  Legacy_1A = 0x4, Legacy_1B = 0x5, Legacy_2G = 0x6, Legacy_2H = 0x7,
  Legacy_2K = 0x8, Loongson_1A = 0x100, Loongson_1B = 0x101,
  Loongson_2E = 0x200, Loongson_2F = 0x201, Loongson_2G = 0x202,
  Loongson_2H = 0x203, Loongson_2K = 0x204, Loongson_3A = 0x300,
  Loongson_3B = 0x301
};
struct loongson_system_configuration {
  u32 nr_cpus;
  u32 nr_nodes;
  int cores_per_node;
  int cores_per_package;
  enum loongson_cpu_type cputype;
};
static struct loongson_system_configuration loongson_sysconf;

#define MAX_PACKAGES 4
/* The chip temperature register addresses, as env.c fills them.  A real
** global of MAX_PACKAGES entries, so ASan sees an index past the end. */
u64 loongson_chiptemp[MAX_PACKAGES];
#define LOONGSON_CHIPTEMP(id) (*(volatile u32 *)(uintptr_t)(loongson_chiptemp[id]))
/* The registers loongson_chiptemp[] points at in the tests. */
static u32 kshim_chip_sensor[MAX_PACKAGES];

/* ---- x86-style port I/O (rs780e-acpi.c) ----
** A 64 KiB port space; the SB700 PM (0xCD6/0xCD7) and PM2 (0xCD0/0xCD1)
** index/data pairs are emulated as two 256-byte register banks.  Every
** index-bank write is logged so tests can check ordering. */
#define KSHIM_NPORTS 0x10000UL
static u8 kshim_ports[KSHIM_NPORTS];
static u8 kshim_pm_regs[256], kshim_pm2_regs[256];
static u8 kshim_pm_idx, kshim_pm2_idx;
static int kshim_port_oob;                 /* accesses past the 16-bit port space */
static int kshim_port_accesses;
struct kshim_pm_write { int bank; u8 reg; u8 val; };
#define KSHIM_LOG_MAX 256
static struct kshim_pm_write kshim_pm_log[KSHIM_LOG_MAX];
static int kshim_pm_nlog;

static inline void kshim_log_pm (int bank, u8 reg, u8 val)
{
  if (kshim_pm_nlog < KSHIM_LOG_MAX) {
    kshim_pm_log[kshim_pm_nlog].bank = bank;
    kshim_pm_log[kshim_pm_nlog].reg = reg;
    kshim_pm_log[kshim_pm_nlog].val = val;
  }
  kshim_pm_nlog++;
}

static inline void outb (u8 v, unsigned long port)
{
  kshim_port_accesses++;
  if (port == 0xCD6)      kshim_pm_idx = v;
  else if (port == 0xCD7) { kshim_pm_regs[kshim_pm_idx] = v; kshim_log_pm (1, kshim_pm_idx, v); }
  else if (port == 0xCD0) kshim_pm2_idx = v;
  else if (port == 0xCD1) { kshim_pm2_regs[kshim_pm2_idx] = v; kshim_log_pm (2, kshim_pm2_idx, v); }
  else if (port < KSHIM_NPORTS) kshim_ports[port] = v;
  else kshim_port_oob++;
}
static inline u8 inb (unsigned long port)
{
  kshim_port_accesses++;
  if (port == 0xCD7) return kshim_pm_regs[kshim_pm_idx];
  if (port == 0xCD1) return kshim_pm2_regs[kshim_pm2_idx];
  if (port < KSHIM_NPORTS) return kshim_ports[port];
  kshim_port_oob++;
  return 0xff;
}
static inline void kshim_out_n (u32 v, unsigned long port, int n)
{
  kshim_port_accesses++;
  if (port + n > KSHIM_NPORTS) { kshim_port_oob++; return; }
  for (int i = 0; i < n; i++)
    kshim_ports[port + i] = (u8)(v >> (8 * i));
}
static inline u32 kshim_in_n (unsigned long port, int n)
{
  u32 v = 0;
  kshim_port_accesses++;
  if (port + n > KSHIM_NPORTS) { kshim_port_oob++; return 0xffffffffu; }
  for (int i = 0; i < n; i++)
    v |= (u32)kshim_ports[port + i] << (8 * i);
  return v;
}
static inline void outw (u16 v, unsigned long port) { kshim_out_n (v, port, 2); }
static inline void outl (u32 v, unsigned long port) { kshim_out_n (v, port, 4); }
static inline u16 inw (unsigned long port) { return (u16)kshim_in_n (port, 2); }
static inline u32 inl (unsigned long port) { return kshim_in_n (port, 4); }

/* ---- platform device / resources / OF ---- */
#define IORESOURCE_IO  0x00000100
#define IORESOURCE_MEM 0x00000200
struct resource {
  resource_size_t start;
  resource_size_t end;
  const char *name;
  unsigned long flags;
};
static inline resource_size_t resource_size (const struct resource *res)
{
  return res->end - res->start + 1;
}
struct of_device_id {
  char name[32];
  char type[32];
  char compatible[128];
  const void *data;
};
struct device_driver {
  const char *name;
  const struct of_device_id *of_match_table;
};
struct platform_device { struct resource *io_res; };
struct platform_driver {
  int (*probe) (struct platform_device *pdev);
  struct device_driver driver;
};
static inline struct resource *
platform_get_resource (struct platform_device *pdev, unsigned int type, unsigned int num)
{
  if (type != IORESOURCE_IO || num != 0)
    return NULL;
  return pdev->io_res;
}
static bool kshim_region_busy;
static int kshim_region_requests;
static resource_size_t kshim_region_start, kshim_region_len;
static struct resource kshim_region_res;
static inline struct resource *
request_region (resource_size_t start, resource_size_t n, const char *name)
{
  kshim_region_requests++;
  if (kshim_region_busy)
    return NULL;
  kshim_region_start = start;
  kshim_region_len = n;
  kshim_region_res.start = start;
  kshim_region_res.end = start + n - 1;
  kshim_region_res.name = name;
  return &kshim_region_res;
}

struct device_node { int refcount; const char *compatible; };
static struct device_node kshim_pm_node;
static bool kshim_have_pm_node;
static bool kshim_iomap_fails;
static int kshim_node_gets, kshim_node_puts;
static void *kshim_mmio;                   /* the mapped PM window */
static size_t kshim_mmio_len;
static const char *kshim_last_compat;

static inline struct device_node *
of_find_compatible_node (struct device_node *from, const char *type, const char *compat)
{
  (void)from; (void)type;
  kshim_last_compat = compat;
  if (!kshim_have_pm_node || strcmp (compat, "loongson,ls2k-pm") != 0)
    return NULL;
  kshim_node_gets++;
  kshim_pm_node.refcount++;
  return &kshim_pm_node;
}
static inline void of_node_put (struct device_node *np)
{
  if (np) {
    kshim_node_puts++;
    np->refcount--;
  }
}
static inline void __iomem *of_iomap (struct device_node *np, int index)
{
  (void)np; (void)index;
  if (kshim_iomap_fails)
    return NULL;
  return kshim_mmio;
}

/* ---- MMIO ---- */
static inline u32 readl (const volatile void __iomem *addr)
{
  return *(const volatile u32 *)addr;
}
static inline void writel (u32 v, volatile void __iomem *addr)
{
  *(volatile u32 *)addr = v;
}

/* ---- reboot hooks (asm/reboot.h, linux/pm.h) ---- */
void (*_machine_restart) (char *command);
void (*pm_power_off) (void);

#endif /* KSHIM_H */
