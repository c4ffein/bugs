/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Minimal userspace stand-ins for the kernel APIs that arch/mips/sgi-ip22/*.c
** reach.  Every shim header (linux/*.h, asm/*.h, irq.h) forwards here.  The
** SGI register headers themselves (asm/sgi/*.h, asm/gio_device.h) are the
** kernel's own, found through -idirafter $(KERNEL)/arch/mips/include.
**
** Hardware is simulated through hook pointers (kshim_*_hook) that each test
** sets; device-model calls are recorded so tests can check what the kernel
** code registered.  One TU per test, so everything here is static. */
#ifndef KSHIM_H
#define KSHIM_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <errno.h>
#include <sys/types.h>
#include "hegel_c.h"

/* ---- types ---- */
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;
typedef uint8_t  __u8;
typedef uint16_t __u16;
typedef uint32_t __u32;
typedef uint64_t __u64;
typedef int8_t   __s8;
typedef int16_t  __s16;
typedef int32_t  __s32;
typedef int64_t  __s64;
typedef u64 phys_addr_t;
typedef u64 resource_size_t;
typedef int spinlock_t;

/* ---- annotations ---- */
#define __init
#define __initdata
#define __exit
#define __iomem
#define __irq_entry
#define asmlinkage
#define __maybe_unused __attribute__((unused))
#define EXPORT_SYMBOL(sym)     extern int kshim_export_dummy
#define EXPORT_SYMBOL_GPL(sym) extern int kshim_export_dummy
#define subsys_initcall(fn) \
  static int (*kshim_initcall_##fn) (void) __attribute__((unused)) = fn
#define HZ 100

#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#define container_of(ptr, type, member) \
  ((type *) ((char *) (void *) (ptr) - offsetof (type, member)))

/* ---- printk: captured into a log the tests can search ---- */
#define KERN_INFO    ""
#define KERN_ERR     ""
#define KERN_ALERT   ""
#define KERN_WARNING ""
#define KERN_DEBUG   ""
static char   kshim_log[16384];
static size_t kshim_loglen;
static __attribute__((format (printf, 1, 2), unused))
int printk (const char *fmt, ...)
{
  va_list ap;
  int n;
  if (kshim_loglen >= sizeof kshim_log - 1)
    return 0;
  va_start (ap, fmt);
  n = vsnprintf (kshim_log + kshim_loglen, sizeof kshim_log - kshim_loglen, fmt, ap);
  va_end (ap);
  if (n > 0) {
    kshim_loglen += (size_t) n;
    if (kshim_loglen > sizeof kshim_log - 1)
      kshim_loglen = sizeof kshim_log - 1;
  }
  return n;
}
#define pr_err(...)  printk (__VA_ARGS__)
#define pr_info(...) printk (__VA_ARGS__)
#define pr_warn(...) printk (__VA_ARGS__)

/* ---- allocation ---- */
#define GFP_KERNEL 0
#define kzalloc_obj(obj, ...) calloc (1, sizeof (obj))
#define kzalloc(sz, gfp) calloc (1, (sz))
#define kmalloc(sz, gfp) malloc (sz)
#define kfree(p) free (p)

/* ---- errors ---- */
#define MAX_ERRNO 4095
static inline int IS_ERR (const void *p)
{ return (unsigned long) p >= (unsigned long) -MAX_ERRNO; }
static inline long PTR_ERR (const void *p) { return (long) p; }
static inline void *ERR_PTR (long e) { return (void *) e; }

/* ---- resources ---- */
struct resource {
  resource_size_t start, end;
  const char *name;
  unsigned long flags;
};
#define IORESOURCE_MEM 0x00000200
static struct resource iomem_resource __attribute__((unused));
static int kshim_request_resource_calls;
static inline int request_resource (struct resource *root, struct resource *r)
{ kshim_request_resource_calls++; return 0; }

/* ---- device model (records registrations) ---- */
struct module;
struct device;
struct device_driver;
struct kobj_uevent_env { char buf[512]; int buflen; };
struct attribute { const char *name; };
struct attribute_group { struct attribute **attrs; };
struct device_attribute {
  struct attribute attr;
  ssize_t (*show) (struct device *, struct device_attribute *, char *);
};
struct bus_type {
  const char *name;
  const struct attribute_group **dev_groups;
  int  (*match) (struct device *, const struct device_driver *);
  int  (*probe) (struct device *);
  void (*remove) (struct device *);
  void (*shutdown) (struct device *);
  int  (*uevent) (const struct device *, struct kobj_uevent_env *);
};
struct device_driver {
  const char *name;
  struct module *owner;
  const struct bus_type *bus;
};
struct device {
  const struct bus_type *bus;
  struct device *parent;
  void (*release) (struct device *);
  struct device_driver *driver;
  char name[64];
  void *driver_data;
  int kref;
  int registered;
};
#define DEVICE_ATTR_RO(_name) \
  struct device_attribute dev_attr_##_name = { .attr = { .name = #_name }, .show = _name##_show }
#define ATTRIBUTE_GROUPS(_name) \
  static const struct attribute_group _name##_group = { .attrs = _name##_attrs }; \
  static const struct attribute_group *_name##_groups[] = { &_name##_group, NULL }

#define KSHIM_MAX_DEV 16
static struct device *kshim_devs[KSHIM_MAX_DEV];
static int kshim_ndevs;
static int kshim_device_register_rc;   /* forced device_register result */
static int kshim_released;             /* release callbacks run */
static int kshim_root_err;             /* forced root_device_register error */
static int kshim_root_unregistered;
static int kshim_bus_register_rc;
static const struct bus_type *kshim_bus;
static struct device kshim_root_dev;

static inline struct device *get_device (struct device *d)
{
  if (d) {
    if (d->kref <= 0)
      hegel_fail ("get_device on a device whose refcount is already 0");
    d->kref++;
  }
  return d;
}
static inline void put_device (struct device *d)
{
  if (!d)
    return;
  if (d->kref <= 0) {
    hegel_fail ("put_device below zero (double put)");
    return;
  }
  if (--d->kref == 0) {
    kshim_released++;
    if (d->release)
      d->release (d);
  }
}
static inline int device_register (struct device *d)
{
  d->kref = 1;                         /* device_initialize */
  if (kshim_device_register_rc)
    return kshim_device_register_rc;   /* device_add failed */
  if (kshim_ndevs < KSHIM_MAX_DEV)
    kshim_devs[kshim_ndevs++] = d;
  d->registered = 1;
  return 0;
}
static inline void device_unregister (struct device *d)
{
  int i;
  for (i = 0; i < kshim_ndevs; i++)
    if (kshim_devs[i] == d) {
      kshim_devs[i] = kshim_devs[--kshim_ndevs];
      break;
    }
  d->registered = 0;
  put_device (d);
}
static __attribute__((format (printf, 2, 3), unused))
int dev_set_name (struct device *d, const char *fmt, ...)
{
  va_list ap;
  va_start (ap, fmt);
  vsnprintf (d->name, sizeof d->name, fmt, ap);
  va_end (ap);
  return 0;
}
static inline struct device *root_device_register (const char *name)
{
  if (kshim_root_err)
    return (struct device *) ERR_PTR (kshim_root_err);
  kshim_root_dev.kref = 1;
  snprintf (kshim_root_dev.name, sizeof kshim_root_dev.name, "%s", name);
  return &kshim_root_dev;
}
static inline void root_device_unregister (struct device *d)
{ kshim_root_unregistered++; }
static inline int bus_register (const struct bus_type *b)
{
  if (kshim_bus_register_rc)
    return kshim_bus_register_rc;
  kshim_bus = b;
  return 0;
}
static inline int driver_register (struct device_driver *drv) { return 0; }
static inline void driver_unregister (struct device_driver *drv) { }
static inline void *dev_get_drvdata (const struct device *d) { return d->driver_data; }
static inline void dev_set_drvdata (struct device *d, void *p) { d->driver_data = p; }
#define PAGE_SIZE 4096
static __attribute__((format (printf, 2, 3), unused))
int sysfs_emit (char *buf, const char *fmt, ...)
{
  va_list ap;
  int n;
  va_start (ap, fmt);
  n = vsnprintf (buf, PAGE_SIZE, fmt, ap);
  va_end (ap);
  return n;
}
static __attribute__((format (printf, 2, 3), unused))
int add_uevent_var (struct kobj_uevent_env *env, const char *fmt, ...)
{
  va_list ap;
  int n;
  va_start (ap, fmt);
  n = vsnprintf (env->buf + env->buflen, sizeof env->buf - env->buflen, fmt, ap);
  va_end (ap);
  if (n < 0 || n >= (int) (sizeof env->buf - env->buflen))
    return -ENOMEM;
  env->buflen += n + 1;                /* NUL-separated, like the kernel */
  return 0;
}

/* ---- MIPS address spaces: identity, so a "bus address" is just a number ---- */
#define CPHYSADDR(a)  ((unsigned long) (a) & 0x1fffffffUL)
#define CKSEG1ADDR(a) ((unsigned long) (a))
#define KSEG1ADDR(a)  ((unsigned long) (a))

/* ---- protected bus reads (asm/paccess.h) ----
** The kernel's __get_dbe loads sizeof(*ptr) bytes, yields 0 or -EFAULT, sets
** the loaded value to 0 on a bus error, and assigns it to x converted to
** __typeof__(*ptr).  The hook gets the address and the access width. */
static long (*kshim_bus_read_hook) (unsigned long addr, int size, unsigned long *val);
#define get_dbe(x, ptr) ({ \
    unsigned long __kv = 0; \
    long __ke = kshim_bus_read_hook ((unsigned long) (ptr), (int) sizeof (*(ptr)), &__kv); \
    if (__ke) __kv = 0; \
    (x) = (__typeof__ (*(ptr))) __kv; \
    __ke; })

/* ---- MMIO ---- */
static u32  (*kshim_readl_hook) (const volatile void *addr);
static void (*kshim_writel_hook) (u32 v, volatile void *addr);
static inline u32 __raw_readl (const volatile void *addr)
{
  if (kshim_readl_hook)
    return kshim_readl_hook (addr);
  return *(const volatile u32 *) addr;
}
static inline void __raw_writel (u32 v, volatile void *addr)
{
  if (kshim_writel_hook)
    kshim_writel_hook (v, addr);
  else
    *(volatile u32 *) addr = v;
}
static void *kshim_ioremap_target;
#define ioremap(phys, size) (kshim_ioremap_target)
#define iob() do { } while (0)

/* port I/O (EISA) */
static u8   (*kshim_inb_hook) (unsigned long port);
static void (*kshim_outb_hook) (u8 v, unsigned long port);
static void (*kshim_outl_hook) (u32 v, unsigned long port);
static inline u8 inb (unsigned long port)
{ return kshim_inb_hook ? kshim_inb_hook (port) : 0xff; }
static inline void outb (u8 v, unsigned long port)
{ if (kshim_outb_hook) kshim_outb_hook (v, port); }
static inline void outl (u32 v, unsigned long port)
{ if (kshim_outl_hook) kshim_outl_hook (v, port); }
static inline void udelay (unsigned long us) { }

/* ---- memblock ---- */
#define KSHIM_MAX_MEMBLOCK 8
static struct { phys_addr_t base, size; } kshim_memblock[KSHIM_MAX_MEMBLOCK];
static int kshim_nmemblock;
static inline int memblock_add (phys_addr_t base, phys_addr_t size)
{
  if (kshim_nmemblock < KSHIM_MAX_MEMBLOCK) {
    kshim_memblock[kshim_nmemblock].base = base;
    kshim_memblock[kshim_nmemblock].size = size;
  }
  kshim_nmemblock++;
  return 0;
}

/* ---- spinlocks (IP28-only code) ---- */
#define spin_lock_irqsave(l, f)      do { (void) (l); (f) = 0; } while (0)
#define spin_unlock_irqrestore(l, f) do { (void) (l); (void) (f); } while (0)

/* ---- interrupts ---- */
#define MIPS_CPU_IRQ_BASE 0
typedef enum { IRQ_NONE = 0, IRQ_HANDLED = 1 } irqreturn_t;
typedef irqreturn_t (*irq_handler_t) (int, void *);
static irq_handler_t kshim_irq_handler;
static unsigned int  kshim_irq_number;
static int           kshim_request_irq_calls;
static inline int request_irq (unsigned int irq, irq_handler_t h, unsigned long flags,
                               const char *name, void *dev)
{
  kshim_request_irq_calls++;
  kshim_irq_number = irq;
  kshim_irq_handler = h;
  return 0;
}
static int kshim_do_irq_calls;
static unsigned int kshim_do_irq_last;
static inline void do_IRQ (unsigned int irq) { kshim_do_irq_calls++; kshim_do_irq_last = irq; }
static int kshim_i8259_inits;
static inline void init_i8259_irqs (void) { kshim_i8259_inits++; }

/* ---- EISA (linux/eisa.h constants) ---- */
#define EISA_SIG_LEN            8
#define EISA_VENDOR_ID_OFFSET   0xC80
#define EISA_DMA1_STATUS        8
#define EISA_INT1_CTRL          0x20
#define EISA_INT2_CTRL          0xA0
#define EISA_DMA2_STATUS        0xD0
#define EISA_DMA2_WRITE_SINGLE  0xD4
#define EISA_EXT_NMI_RESET_CTRL 0x461
static int EISA_bus;

#endif /* KSHIM_H */
