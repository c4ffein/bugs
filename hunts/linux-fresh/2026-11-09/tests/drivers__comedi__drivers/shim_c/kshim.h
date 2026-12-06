/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* H10.c's userspace stand-in for the kernel API the comedi board drivers
** use.  Every shim header under shim_c/linux/ includes this file first.
** Hardware access is a no-op (reads return 0), locks are no-ops, memory
** comes from malloc, and WARN_ON / BUG_ON / BUG fail the hegel test case.
** Only the tested pure helpers (cmdtest, ns->divisor, chanlist checks,
** munge) are ever called; the rest only has to compile. */
#ifndef H10C_KSHIM_H
#define H10C_KSHIM_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <limits.h>
#include <errno.h>
#include <ctype.h>
#include <linux/types.h>   /* the system's uapi copy: __u8 .. __u64, __le32 */
#include "hegel_c.h"

/* glibc's <endian.h> defines both of these unconditionally; the kernel
** defines only the one matching the CPU (x86-64: little endian). */
#undef __BIG_ENDIAN
#ifndef __LITTLE_ENDIAN
#define __LITTLE_ENDIAN 1234
#endif

#ifndef ENOTSUPP
#define ENOTSUPP 524
#endif

typedef __u8  u8;
typedef __u16 u16;
typedef __u32 u32;
typedef __u64 u64;
typedef __s8  s8;
typedef __s16 s16;
typedef __s32 s32;
typedef __s64 s64;
typedef u64 dma_addr_t;
typedef u64 resource_size_t;
typedef u64 phys_addr_t;
typedef unsigned int gfp_t;

#define __iomem
#define __user
#define __force
#define __counted_by(x)
#define __must_check
#define __maybe_unused __attribute__((unused))
#define __always_inline inline
#define __init
#define __exit
#define __packed __attribute__((packed))
#define fallthrough __attribute__((__fallthrough__))
#define likely(x) (x)
#define unlikely(x) (x)

#define IS_ENABLED(option) 0

#define BIT(nr) (1UL << (nr))
#define BITS_PER_LONG 64
#define PAGE_SHIFT 12
#define PAGE_SIZE (1UL << PAGE_SHIFT)
#define GENMASK(h, l) (((~0UL) << (l)) & (~0UL >> (BITS_PER_LONG - 1 - (h))))
#define ARRAY_SIZE(arr) (sizeof(arr) / sizeof((arr)[0]))
#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))
/* Rounds half away from zero, for signed and unsigned operands alike. */
#define DIV_ROUND_CLOSEST(x, divisor) ({                                  \
  __typeof__(x) h10c_x_ = (x);                                            \
  __typeof__(divisor) h10c_d_ = (divisor);                                \
  (((__typeof__(x))-1) > 0 || ((__typeof__(divisor))-1) > 0 ||            \
   ((h10c_x_ > 0) == (h10c_d_ > 0))) ?                                    \
    ((h10c_x_ + (h10c_d_ / 2)) / h10c_d_) :                               \
    ((h10c_x_ - (h10c_d_ / 2)) / h10c_d_); })
/* do_div(n, base): n (a u64 lvalue) becomes n / base; returns n % base. */
#define do_div(n, base) ({                                                \
  uint32_t h10c_b_ = (base);                                              \
  uint32_t h10c_r_ = (uint32_t)((n) % h10c_b_);                           \
  (n) = (n) / h10c_b_;                                                    \
  h10c_r_; })
#define min(a, b) ({ __typeof__(a) h10c_a_ = (a); __typeof__(b) h10c_b2_ = (b); \
                     h10c_a_ < h10c_b2_ ? h10c_a_ : h10c_b2_; })
#define max(a, b) ({ __typeof__(a) h10c_a_ = (a); __typeof__(b) h10c_b2_ = (b); \
                     h10c_a_ > h10c_b2_ ? h10c_a_ : h10c_b2_; })
#define min_t(t, a, b) ((t)(a) < (t)(b) ? (t)(a) : (t)(b))
#define max_t(t, a, b) ((t)(a) > (t)(b) ? (t)(a) : (t)(b))
#define upper_32_bits(n) ((u32)(((u64)(n)) >> 32))
#define lower_32_bits(n) ((u32)((n) & 0xffffffff))
#define READ_ONCE(x) (x)
#define WRITE_ONCE(x, v) ((x) = (v))
#define barrier() do { } while (0)
#define mb() do { } while (0)
#define rmb() do { } while (0)
#define wmb() do { } while (0)

/* ---- assertions: a WARN/BUG reached by valid input is a finding ---- */
#define WARN_ON(cond) ({ int h10c_c_ = !!(cond);                          \
  if (h10c_c_) hegel_fail_with_origin ("WARN_ON at " __FILE__,            \
                                       "WARN_ON(" #cond ")");             \
  h10c_c_; })
#define WARN_ON_ONCE(cond) WARN_ON(cond)
#define WARN(cond, ...) WARN_ON(cond)
#define WARN_ONCE(cond, ...) WARN_ON(cond)
#define BUG() hegel_fail_with_origin ("BUG at " __FILE__, "BUG()")
#define BUG_ON(cond) do { if (cond) hegel_fail_with_origin ("BUG_ON at " __FILE__, \
                                                   "BUG_ON(" #cond ")"); } while (0)
#define lockdep_assert_held(l) do { } while (0)
/* checked at run time (attach paths only), so a layout surprise in a shim
** cannot break the build */
#define BUILD_BUG_ON(cond) do { if (cond) BUG (); } while (0)

/* ---- printk ---- */
#define printk(...) do { } while (0)
#define pr_err(...) do { } while (0)
#define pr_warn(...) do { } while (0)
#define pr_info(...) do { } while (0)
#define pr_debug(...) do { } while (0)
#define dev_dbg(dev, ...) do { (void)(dev); } while (0)
#define dev_info(dev, ...) do { (void)(dev); } while (0)
#define dev_notice(dev, ...) do { (void)(dev); } while (0)
#define dev_warn(dev, ...) do { (void)(dev); } while (0)
#define dev_err(dev, ...) do { (void)(dev); } while (0)
#define dev_warn_once(dev, ...) do { (void)(dev); } while (0)
#define dev_err_ratelimited(dev, ...) do { (void)(dev); } while (0)

/* ---- module / export ---- */
struct module;
#define THIS_MODULE ((struct module *)0)
#define EXPORT_SYMBOL(sym)
#define EXPORT_SYMBOL_GPL(sym)
#define MODULE_AUTHOR(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_LICENSE(x)
#define MODULE_FIRMWARE(x)
#define MODULE_IMPORT_NS(x)
#define MODULE_DEVICE_TABLE(type, name)
#define module_driver(drv, ...)
#define module_init(fn)
#define module_exit(fn)
#define module_param(name, type, perm)
#define MODULE_PARM_DESC(name, desc)

/* ---- error pointers ---- */
#define MAX_ERRNO 4095
static inline void *ERR_PTR (long error) { return (void *)error; }
static inline long PTR_ERR (const void *ptr) { return (long)ptr; }
static inline bool IS_ERR (const void *ptr)
{
  return (unsigned long)ptr >= (unsigned long)-MAX_ERRNO;
}
static inline bool IS_ERR_OR_NULL (const void *ptr) { return !ptr || IS_ERR (ptr); }

/* ---- locks and sync (single-threaded: no-ops) ---- */
typedef struct { int h10c_unused; } spinlock_t;
struct mutex { int h10c_unused; };
struct rw_semaphore { int h10c_unused; };
struct kref { int h10c_unused; };
struct completion { int h10c_unused; };
typedef struct { int h10c_unused; } wait_queue_head_t;
typedef struct { int refs; } refcount_t;
struct fasync_struct;
#define spin_lock_init(l) do { (void)(l); } while (0)
#define spin_lock(l) do { (void)(l); } while (0)
#define spin_unlock(l) do { (void)(l); } while (0)
#define spin_lock_irq(l) do { (void)(l); } while (0)
#define spin_unlock_irq(l) do { (void)(l); } while (0)
#define spin_lock_irqsave(l, flags) do { (void)(l); (flags) = 0; } while (0)
#define spin_unlock_irqrestore(l, flags) do { (void)(l); (void)(flags); } while (0)
#define mutex_init(m) do { (void)(m); } while (0)
#define mutex_lock(m) do { (void)(m); } while (0)
#define mutex_unlock(m) do { (void)(m); } while (0)
#define smp_processor_id() 0
#define hard_smp_processor_id() 0

static inline void set_bit (long nr, volatile unsigned long *addr)
{
  addr[nr / BITS_PER_LONG] |= 1UL << (nr % BITS_PER_LONG);
}
static inline void clear_bit (long nr, volatile unsigned long *addr)
{
  addr[nr / BITS_PER_LONG] &= ~(1UL << (nr % BITS_PER_LONG));
}
static inline bool test_bit (long nr, const volatile unsigned long *addr)
{
  return (addr[nr / BITS_PER_LONG] >> (nr % BITS_PER_LONG)) & 1UL;
}
static inline bool test_and_set_bit (long nr, volatile unsigned long *addr)
{
  bool old = test_bit (nr, addr);
  set_bit (nr, addr);
  return old;
}
static inline bool test_and_clear_bit (long nr, volatile unsigned long *addr)
{
  bool old = test_bit (nr, addr);
  clear_bit (nr, addr);
  return old;
}

/* ---- memory ---- */
#define GFP_KERNEL 0u
#define GFP_ATOMIC 1u
#define GFP_DMA 2u
#define __GFP_ZERO 4u
static inline void *kmalloc (size_t n, gfp_t f) { (void)f; return malloc (n ? n : 1); }
static inline void *kzalloc (size_t n, gfp_t f) { (void)f; return calloc (1, n ? n : 1); }
static inline void *kcalloc (size_t n, size_t s, gfp_t f)
{
  (void)f;
  return calloc (n ? n : 1, s ? s : 1);
}
static inline void *kmalloc_array (size_t n, size_t s, gfp_t f)
{
  (void)f;
  return malloc ((n ? n : 1) * (s ? s : 1));
}
static inline void *krealloc (const void *p, size_t n, gfp_t f)
{
  (void)f;
  return realloc ((void *)p, n ? n : 1);
}
static inline void kfree (const void *p) { free ((void *)p); }
#define kmalloc_obj(T, ...) ((__typeof__(T) *)calloc (1, sizeof (T)))
#define kzalloc_obj(T, ...) ((__typeof__(T) *)calloc (1, sizeof (T)))
#define kmalloc_objs(T, n, ...) ((__typeof__(T) *)calloc ((n) ? (n) : 1, sizeof (T)))
#define kzalloc_objs(T, n, ...) ((__typeof__(T) *)calloc ((n) ? (n) : 1, sizeof (T)))

/* ---- devices, DMA ---- */
struct device { const char *init_name; };
enum dma_data_direction {
  DMA_BIDIRECTIONAL = 0,
  DMA_TO_DEVICE = 1,
  DMA_FROM_DEVICE = 2,
  DMA_NONE = 3,
};
static inline void *dma_alloc_coherent (struct device *d, size_t n, dma_addr_t *h, gfp_t f)
{
  (void)d; (void)f;
  void *p = calloc (1, n ? n : 1);
  *h = (dma_addr_t)(uintptr_t)p;
  return p;
}
static inline void dma_free_coherent (struct device *d, size_t n, void *p, dma_addr_t h)
{
  (void)d; (void)n; (void)h;
  free (p);
}
static inline int dma_set_mask (struct device *d, u64 m) { (void)d; (void)m; return 0; }
#define DMA_BIT_MASK(n) (((n) == 64) ? ~0ULL : ((1ULL << (n)) - 1))

/* ---- port and memory-mapped I/O: writes vanish, reads return 0 ---- */
static inline u8 inb (unsigned long p) { (void)p; return 0; }
static inline u16 inw (unsigned long p) { (void)p; return 0; }
static inline u32 inl (unsigned long p) { (void)p; return 0; }
static inline void outb (u8 v, unsigned long p) { (void)v; (void)p; }
static inline void outw (u16 v, unsigned long p) { (void)v; (void)p; }
static inline void outl (u32 v, unsigned long p) { (void)v; (void)p; }
static inline void insw (unsigned long p, void *buf, unsigned long n)
{
  (void)p;
  memset (buf, 0, n * 2);
}
static inline void insb (unsigned long p, void *buf, unsigned long n)
{
  (void)p;
  memset (buf, 0, n);
}
static inline u8 readb (const volatile void *a) { (void)a; return 0; }
static inline u16 readw (const volatile void *a) { (void)a; return 0; }
static inline u32 readl (const volatile void *a) { (void)a; return 0; }
/* A test may watch MMIO writes (address, value, width in bytes). */
static void (*h10c_mmio_write_hook) (volatile void *addr, u32 val, int width)
  __attribute__((unused));
static inline void writeb (u8 v, volatile void *a)
{
  if (h10c_mmio_write_hook) h10c_mmio_write_hook (a, v, 1);
}
static inline void writew (u16 v, volatile void *a)
{
  if (h10c_mmio_write_hook) h10c_mmio_write_hook (a, v, 2);
}
static inline void writel (u32 v, volatile void *a)
{
  if (h10c_mmio_write_hook) h10c_mmio_write_hook (a, v, 4);
}
static inline u32 ioread32 (const volatile void *a) { (void)a; return 0; }
static inline void iowrite32 (u32 v, volatile void *a) { (void)v; (void)a; }
static inline void iounmap (volatile void *a) { (void)a; }
static inline void *ioremap (resource_size_t o, size_t n) { (void)o; (void)n; return NULL; }
static inline void release_region (resource_size_t s, resource_size_t n) { (void)s; (void)n; }

#define cpu_to_le32(x) ((u32)(x))
#define le32_to_cpu(x) ((u32)(x))
#define cpu_to_le16(x) ((u16)(x))
#define le16_to_cpu(x) ((u16)(x))

/* ---- time ---- */
#define udelay(n) do { (void)(n); } while (0)
#define ndelay(n) do { (void)(n); } while (0)
#define mdelay(n) do { (void)(n); } while (0)
#define msleep(n) do { (void)(n); } while (0)
#define usleep_range(a, b) do { (void)(a); (void)(b); } while (0)
#define msleep_interruptible(n) ((void)(n), 0)
#define HZ 100
static unsigned long jiffies __attribute__((unused));
#define time_after(a, b) ((long)((b) - (a)) < 0)
#define time_before(a, b) time_after(b, a)
#define msecs_to_jiffies(m) ((unsigned long)(m) / 10)
#define time_after_eq(a, b) ((long)((a) - (b)) >= 0)
struct timer_list {
  unsigned long expires;
  void (*function) (struct timer_list *);
  unsigned int flags;
};
#define timer_setup(t, fn, fl) do { (t)->function = (fn); (t)->flags = (fl); } while (0)
static inline void add_timer (struct timer_list *t) { (void)t; }
static inline int timer_shutdown_sync (struct timer_list *t) { (void)t; return 0; }
static inline int del_timer_sync (struct timer_list *t) { (void)t; return 0; }
#define container_of(ptr, type, member) ((type *)((char *)(ptr) - offsetof (type, member)))
#define timer_container_of(var, t, field) container_of (t, __typeof__(*(var)), field)

/* ---- lib/hexdump.c ---- */
static inline int hex_to_bin (unsigned char ch)
{
  if (ch >= '0' && ch <= '9')
    return ch - '0';
  ch |= 0x20;
  if (ch >= 'a' && ch <= 'f')
    return ch - 'a' + 10;
  return -1;
}

/* ---- interrupts ---- */
typedef int irqreturn_t;
#define IRQ_NONE 0
#define IRQ_HANDLED 1
#define IRQ_RETVAL(x) ((x) ? IRQ_HANDLED : IRQ_NONE)
#define IRQF_SHARED 0x80u
typedef irqreturn_t (*irq_handler_t) (int, void *);
static inline int request_irq (unsigned int irq, irq_handler_t h, unsigned long f,
                               const char *name, void *dev)
{
  (void)irq; (void)h; (void)f; (void)name; (void)dev;
  return -EINVAL;
}
static inline const void *free_irq (unsigned int irq, void *dev)
{
  (void)irq; (void)dev;
  return NULL;
}

/* ---- PCI ---- */
#define PCI_ANY_ID (~0u)
struct pci_device_id {
  u32 vendor, device;
  u32 subvendor, subdevice;
  u32 class, class_mask;
  unsigned long driver_data;
};
struct pci_bus { unsigned char number; };
struct pci_dev {
  struct device dev;
  struct pci_bus *bus;
  unsigned int devfn;
  unsigned int irq;
  unsigned short vendor, device;
  unsigned short subsystem_vendor, subsystem_device;
};
#define PCI_SLOT(devfn) (((devfn) >> 3) & 0x1f)
#define PCI_FUNC(devfn) ((devfn) & 0x07)
#define PCI_COMMAND 0x04
#define PCI_VENDOR_ID_AMCC 0x10e8
static inline int pci_read_config_word (const struct pci_dev *d, int where, u16 *val)
{
  (void)d; (void)where;
  *val = 0;
  return 0;
}
static inline int pci_write_config_word (const struct pci_dev *d, int where, u16 val)
{
  (void)d; (void)where; (void)val;
  return 0;
}
#define be16_to_cpu(x) __builtin_bswap16 ((u16)(x))
#define cpu_to_be16(x) __builtin_bswap16 ((u16)(x))
#define be32_to_cpu(x) __builtin_bswap32 ((u32)(x))
#define cpu_to_be32(x) __builtin_bswap32 ((u32)(x))
struct pci_driver {
  const char *name;
  const struct pci_device_id *id_table;
  int (*probe) (struct pci_dev *, const struct pci_device_id *);
  void (*remove) (struct pci_dev *);
};
/* Vendor names are not expanded: no pci_ids.h needed. */
#define PCI_VDEVICE(vend, dev) .vendor = 0, .device = (dev), \
  .subvendor = PCI_ANY_ID, .subdevice = PCI_ANY_ID, 0, 0
#define PCI_DEVICE(vend, dev) .vendor = 0, .device = 0, \
  .subvendor = PCI_ANY_ID, .subdevice = PCI_ANY_ID, 0, 0
#define PCI_DEVICE_SUB(vend, dev, svend, sdev) .vendor = 0, .device = 0, \
  .subvendor = 0, .subdevice = 0
#define to_pci_dev(d) ((struct pci_dev *)(d))
static inline resource_size_t pci_resource_start (struct pci_dev *d, int bar)
{
  (void)d; (void)bar;
  return 0;
}
static inline resource_size_t pci_resource_len (struct pci_dev *d, int bar)
{
  (void)d; (void)bar;
  return 0;
}
static inline void *pci_ioremap_bar (struct pci_dev *d, int bar)
{
  (void)d; (void)bar;
  return NULL;
}
static inline void pci_set_master (struct pci_dev *d) { (void)d; }
static inline const char *pci_name (const struct pci_dev *d) { (void)d; return "pci"; }
static inline struct pci_dev *pci_get_device (unsigned int v, unsigned int d,
                                              struct pci_dev *from)
{
  (void)v; (void)d; (void)from;
  return NULL;
}
static inline void pci_dev_put (struct pci_dev *d) { (void)d; }
static inline struct pci_dev *pci_dev_get (struct pci_dev *d) { return d; }
#define for_each_pci_dev(d) while (((d) = pci_get_device (PCI_ANY_ID, PCI_ANY_ID, (d))) != NULL)

#endif /* H10C_KSHIM_H */
