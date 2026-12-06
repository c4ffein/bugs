/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-ins for the kernel API used by drivers/crypto/hisilicon/hpre/hpre_main.c
** and by the real include/linux/hisi_acc_qm.h it pulls in (through hpre.h).  Every
** shim_main/linux/<x>.h header is a one-line wrapper around this file, so whichever header
** the kernel code includes first defines everything.
**
** MMIO: readl/writel dereference the address (qm->io_base points at a heap block sized
** exactly like the register window, so an out-of-window access is an ASan report) and
** writel records (offset, value) in kshim_mmio_log so a test can check which registers a
** function touched.  Polls (readl_relaxed_poll_timeout) re-read a few times and give up:
** memory does not change by itself.
**
** kstrto* and simple_{read,write}_to_buffer are re-implementations of lib/kstrtox.c and
** fs/libfs.c semantics (base 0 autodetect, optional '+', one trailing '\n', -ERANGE on
** overflow; param_set_int parses with base 0, as kernel/params.c does). */
#ifndef HPRE_MAIN_KSHIM_H
#define HPRE_MAIN_KSHIM_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <ctype.h>
#include <sys/types.h>
#include "hegel_c.h"

/* ---- compiler / annotation macros ---- */
#define __iomem
#define __user
#define __force
#define __bitwise
#define __must_check
#define __init
#define __exit
#define __counted_by_ptr(x)
#define __counted_by(x)
#define noinline __attribute__((noinline))
#define likely(x)   __builtin_expect(!!(x), 1)
#define unlikely(x) __builtin_expect(!!(x), 0)
#define IS_ENABLED(x) 0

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
typedef uint16_t __le16;
typedef uint32_t __le32;
typedef uint64_t __le64;
typedef u64 dma_addr_t;
typedef u64 resource_size_t;
typedef unsigned int gfp_t;
typedef unsigned short umode_t;
typedef unsigned int pci_ers_result_t;
typedef unsigned int pci_channel_state_t;
typedef void *acpi_handle;

#define GFP_KERNEL 0u

typedef struct { int counter; } atomic_t;
typedef struct { s64 counter; } atomic64_t;
typedef struct { int dummy; } spinlock_t;
struct mutex { int dummy; };
struct rw_semaphore { int dummy; };
struct idr { int dummy; };
struct work_struct { int dummy; };
struct workqueue_struct;
struct module;
struct scatterlist;
struct uacce_device;
struct uacce_queue;

enum dma_data_direction {
  DMA_BIDIRECTIONAL = 0,
  DMA_TO_DEVICE = 1,
  DMA_FROM_DEVICE = 2,
  DMA_NONE = 3,
};

/* ---- bit helpers ---- */
#define BITS_PER_LONG 64
#define BIT(nr) (1UL << (nr))
#define GENMASK(h, l) (((~0UL) - (1UL << (l)) + 1) & (~0UL >> (BITS_PER_LONG - 1 - (h))))
#define FIELD_PREP(mask, val) \
  ((typeof(mask))(((unsigned long long)(val) << __builtin_ctzll(mask)) & (mask)))
#define FIELD_GET(mask, reg) \
  ((typeof(mask))(((reg) & (mask)) >> __builtin_ctzll(mask)))
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define container_of(ptr, type, member) ((type *)((char *)(ptr) - offsetof(type, member)))

static inline bool
test_bit (long nr, const volatile unsigned long *addr)
{
  return (addr[nr / BITS_PER_LONG] >> (nr % BITS_PER_LONG)) & 1UL;
}

static inline void
set_bit (long nr, volatile unsigned long *addr)
{
  addr[nr / BITS_PER_LONG] |= 1UL << (nr % BITS_PER_LONG);
}

static inline void
clear_bit (long nr, volatile unsigned long *addr)
{
  addr[nr / BITS_PER_LONG] &= ~(1UL << (nr % BITS_PER_LONG));
}

/* ---- atomics / locks (single-threaded) ---- */
static inline s64 atomic64_read (const atomic64_t *v) { return v->counter; }
static inline void atomic64_set (atomic64_t *v, s64 i) { v->counter = i; }
static inline int atomic_read (const atomic_t *v) { return v->counter; }
static inline void atomic_set (atomic_t *v, int i) { v->counter = i; }

#define spin_lock_init(l)   ((void)(l))
#define spin_lock_irq(l)    ((void)(l))
#define spin_unlock_irq(l)  ((void)(l))
#define spin_lock(l)        ((void)(l))
#define spin_unlock(l)      ((void)(l))
#define mutex_init(m)       ((void)(m))
#define mutex_lock(m)       ((void)(m))
#define mutex_unlock(m)     ((void)(m))

/* ---- lists ---- */
struct list_head { struct list_head *next, *prev; };

static inline void
INIT_LIST_HEAD (struct list_head *l)
{
  l->next = l;
  l->prev = l;
}

static inline void
list_add_tail (struct list_head *n, struct list_head *head)
{
  struct list_head *prev = head->prev;
  n->next = head;
  n->prev = prev;
  prev->next = n;
  head->prev = n;
}

static inline void
list_del (struct list_head *e)
{
  e->prev->next = e->next;
  e->next->prev = e->prev;
  e->next = NULL;
  e->prev = NULL;
}

/* ---- logging (silenced; arguments still evaluated for their device) ---- */
#define pr_err(...)            do { } while (0)
#define pr_info(...)           do { } while (0)
#define dev_err(dev, ...)      do { (void)(dev); } while (0)
#define dev_warn(dev, ...)     do { (void)(dev); } while (0)
#define dev_info(dev, ...)     do { (void)(dev); } while (0)
#define pci_err(pdev, ...)     do { (void)(pdev); } while (0)
#define pci_warn(pdev, ...)    do { (void)(pdev); } while (0)
#define pci_info(pdev, ...)    do { (void)(pdev); } while (0)

/* ---- module / init glue ---- */
#define THIS_MODULE ((struct module *)0)
#define KSHIM_DECL_SINK extern int kshim_decl_sink
#define MODULE_DEVICE_TABLE(type, name)       KSHIM_DECL_SINK
#define MODULE_PARM_DESC(name, desc)          KSHIM_DECL_SINK
#define MODULE_LICENSE(x)                     KSHIM_DECL_SINK
#define MODULE_AUTHOR(x)                      KSHIM_DECL_SINK
#define MODULE_DESCRIPTION(x)                 KSHIM_DECL_SINK
#define MODULE_IMPORT_NS(x)                   KSHIM_DECL_SINK
#define module_param_cb(name, ops, arg, perm) KSHIM_DECL_SINK
#define module_init(fn)                       KSHIM_DECL_SINK
#define module_exit(fn)                       KSHIM_DECL_SINK
#define EXPORT_SYMBOL_GPL(sym)                KSHIM_DECL_SINK
#define EXPORT_SYMBOL(sym)                    KSHIM_DECL_SINK

/* ---- devices ---- */
struct device { const char *init_name; };

static inline const char *
dev_name (const struct device *dev)
{
  return dev->init_name ? dev->init_name : "0000:00:00.0";
}

struct dev_pm_ops {
  int (*runtime_suspend)(struct device *dev);
  int (*runtime_resume)(struct device *dev);
  int (*runtime_idle)(struct device *dev);
};
#define SET_RUNTIME_PM_OPS(s, r, i) .runtime_suspend = (s), .runtime_resume = (r), .runtime_idle = (i),

struct device_driver { const struct dev_pm_ops *pm; };

#define PCI_ANY_ID (~0U)
#define PCI_VENDOR_ID_HUAWEI          0x19e5
#define PCI_DEVICE_ID_HUAWEI_HPRE_VF  0xa259

struct pci_device_id {
  u32 vendor, device, subvendor, subdevice, class, class_mask;
  unsigned long driver_data;
};
#define PCI_DEVICE(vend, dev) \
  .vendor = (vend), .device = (dev), .subvendor = PCI_ANY_ID, .subdevice = PCI_ANY_ID

struct pci_dev {
  struct device dev;
  unsigned short vendor;
  unsigned short device;
  u8 revision;
  void *driver_data;
};

static inline void *pci_get_drvdata (struct pci_dev *pdev) { return pdev->driver_data; }

struct pci_error_handlers {
  pci_ers_result_t (*error_detected)(struct pci_dev *dev, pci_channel_state_t error);
  pci_ers_result_t (*slot_reset)(struct pci_dev *dev);
  void (*reset_prepare)(struct pci_dev *dev);
  void (*reset_done)(struct pci_dev *dev);
};

struct pci_driver {
  const char *name;
  const struct pci_device_id *id_table;
  int (*probe)(struct pci_dev *dev, const struct pci_device_id *id);
  void (*remove)(struct pci_dev *dev);
  int (*sriov_configure)(struct pci_dev *dev, int num_vfs);
  const struct pci_error_handlers *err_handler;
  void (*shutdown)(struct pci_dev *dev);
  struct device_driver driver;
};

static inline int pci_register_driver (struct pci_driver *drv) { (void)drv; return 0; }
static inline void pci_unregister_driver (struct pci_driver *drv) { (void)drv; }

static inline int cpu_to_node (int cpu) { (void)cpu; return 0; }
static inline int raw_smp_processor_id (void) { return 0; }

/* ---- memory: kcalloc/kfree are libc; devm_* blocks are released by kshim_devm_release ---- */
#define KSHIM_MAX_DEVM 256
static void *kshim_devm_blocks[KSHIM_MAX_DEVM] __attribute__((unused));
static int kshim_ndevm __attribute__((unused));

static inline void *
kshim_devm_zalloc (struct device *dev, size_t size)
{
  void *p;
  (void)dev;
  if (kshim_ndevm >= KSHIM_MAX_DEVM)
    return NULL;
  p = calloc (1, size ? size : 1);
  if (p)
    kshim_devm_blocks[kshim_ndevm++] = p;
  return p;
}

static inline void
kshim_devm_release (void)
{
  int i;
  for (i = 0; i < kshim_ndevm; i++)
    free (kshim_devm_blocks[i]);
  kshim_ndevm = 0;
}

#define devm_kzalloc_obj(DEV, P, ...) \
  ((typeof(P) *)kshim_devm_zalloc ((DEV), sizeof(typeof(P))))
#define devm_kzalloc_objs(DEV, P, COUNT, ...) \
  ((typeof(P) *)kshim_devm_zalloc ((DEV), sizeof(typeof(P)) * (size_t)(COUNT)))

static inline void *kcalloc (size_t n, size_t size, gfp_t flags) { (void)flags; return calloc (n, size); }
static inline void *kzalloc (size_t size, gfp_t flags) { (void)flags; return calloc (1, size); }
static inline void kfree (const void *p) { free ((void *)p); }

/* ---- MMIO ---- */
#define KSHIM_MMIO_LOG_MAX 8192
struct kshim_mmio {
  u8 *base;
  size_t size;
  u32 log_off[KSHIM_MMIO_LOG_MAX];
  u32 log_val[KSHIM_MMIO_LOG_MAX];
  int nlog;
  int log_overflow;
  int stray;          /* writes outside [base, base+size) */
};
static struct kshim_mmio kshim_mmio __attribute__((unused));

static inline void
kshim_mmio_attach (u8 *base, size_t size)
{
  kshim_mmio.base = base;
  kshim_mmio.size = size;
  kshim_mmio.nlog = 0;
  kshim_mmio.log_overflow = 0;
  kshim_mmio.stray = 0;
}

static inline void
kshim_mmio_log_reset (void)
{
  kshim_mmio.nlog = 0;
  kshim_mmio.log_overflow = 0;
}

static inline void
kshim_mmio_log_write (const volatile void *addr, u32 val)
{
  const u8 *a = (const u8 *)addr;
  if (!kshim_mmio.base || a < kshim_mmio.base || a + 4 > kshim_mmio.base + kshim_mmio.size) {
    kshim_mmio.stray++;
    return;
  }
  if (kshim_mmio.nlog >= KSHIM_MMIO_LOG_MAX) {
    kshim_mmio.log_overflow = 1;
    return;
  }
  kshim_mmio.log_off[kshim_mmio.nlog] = (u32)(a - kshim_mmio.base);
  kshim_mmio.log_val[kshim_mmio.nlog] = val;
  kshim_mmio.nlog++;
}

static inline u32 readl (const volatile void __iomem *addr) { return *(const volatile u32 *)addr; }

static inline void
writel (u32 val, volatile void __iomem *addr)
{
  kshim_mmio_log_write (addr, val);
  *(volatile u32 *)addr = val;
}

#define readl_relaxed(a)     readl (a)
#define writel_relaxed(v, a) writel ((v), (a))

#define readl_relaxed_poll_timeout(addr, val, cond, delay_us, timeout_us) \
  ({ \
    int kshim__ret = -ETIMEDOUT; \
    int kshim__i; \
    (void)(delay_us); \
    (void)(timeout_us); \
    for (kshim__i = 0; kshim__i < 3; kshim__i++) { \
      (val) = readl_relaxed (addr); \
      if (cond) { \
        kshim__ret = 0; \
        break; \
      } \
    } \
    kshim__ret; \
  })
#define readl_poll_timeout readl_relaxed_poll_timeout

static inline void usleep_range (unsigned long a, unsigned long b) { (void)a; (void)b; }

/* ---- user copies (the "user" buffer is plain memory here) ---- */
static inline unsigned long
copy_to_user (void __user *to, const void *from, unsigned long n)
{
  memcpy (to, from, n);
  return 0;
}

static inline unsigned long
copy_from_user (void *to, const void __user *from, unsigned long n)
{
  memcpy (to, from, n);
  return 0;
}

/* ---- files / debugfs / seq_file ---- */
struct inode { void *i_private; };
struct file { void *private_data; };
struct seq_file {
  void *private;
  char buf[4096];
  size_t count;
};

struct file_operations {
  struct module *owner;
  int (*open)(struct inode *inode, struct file *file);
  ssize_t (*read)(struct file *file, char __user *buf, size_t count, loff_t *pos);
  ssize_t (*write)(struct file *file, const char __user *buf, size_t count, loff_t *pos);
  int (*show)(struct seq_file *s, void *unused);          /* DEFINE_SHOW_ATTRIBUTE */
  int (*attr_get)(void *data, u64 *val);                   /* DEFINE_DEBUGFS_ATTRIBUTE */
  int (*attr_set)(void *data, u64 val);
};

static inline int simple_open (struct inode *inode, struct file *file)
{
  if (inode && inode->i_private)
    file->private_data = inode->i_private;
  return 0;
}

static inline ssize_t
simple_read_from_buffer (void __user *to, size_t count, loff_t *ppos, const void *from,
                         size_t available)
{
  loff_t pos = *ppos;
  size_t ret;

  if (pos < 0)
    return -EINVAL;
  if ((size_t)pos >= available || !count)
    return 0;
  if (count > available - pos)
    count = available - pos;
  ret = copy_to_user (to, (const char *)from + pos, count);
  if (ret == count)
    return -EFAULT;
  count -= ret;
  *ppos = pos + count;
  return count;
}

static inline ssize_t
simple_write_to_buffer (void *to, size_t available, loff_t *ppos, const void __user *from,
                        size_t count)
{
  loff_t pos = *ppos;
  size_t res;

  if (pos < 0)
    return -EINVAL;
  if ((size_t)pos >= available || !count)
    return 0;
  if (count > available - pos)
    count = available - pos;
  res = copy_from_user ((char *)to + pos, from, count);
  if (res == count)
    return -EFAULT;
  count -= res;
  *ppos = pos + count;
  return count;
}

static inline void seq_printf (struct seq_file *s, const char *fmt, ...)
  __attribute__((format(printf, 2, 3)));
static inline void
seq_printf (struct seq_file *s, const char *fmt, ...)
{
  va_list ap;
  int n;
  if (s->count >= sizeof (s->buf))
    return;
  va_start (ap, fmt);
  n = vsnprintf (s->buf + s->count, sizeof (s->buf) - s->count, fmt, ap);
  va_end (ap);
  if (n > 0)
    s->count += ((size_t)n < sizeof (s->buf) - s->count) ? (size_t)n
                                                          : sizeof (s->buf) - s->count - 1;
}

#define DEFINE_SHOW_ATTRIBUTE(__name) \
  static const struct file_operations __name##_fops = { \
    .owner = THIS_MODULE, \
    .show = __name##_show, \
  }

#define DEFINE_DEBUGFS_ATTRIBUTE(__fops, __get, __set, __fmt) \
  static const struct file_operations __fops = { \
    .owner = THIS_MODULE, \
    .attr_get = (__get), \
    .attr_set = (__set), \
  }

struct debugfs_reg32 {
  char *name;
  unsigned long offset;
};

struct debugfs_regset32 {
  const struct debugfs_reg32 *regs;
  int nregs;
  void __iomem *base;
  struct device *dev;
};

#define KSHIM_MAX_DENTRY 96
struct dentry {
  char name[32];
  struct dentry *parent;
  void *data;
  const struct file_operations *fops;
  umode_t mode;
  int is_dir;
};
static struct dentry kshim_dentry[KSHIM_MAX_DENTRY] __attribute__((unused));
static int kshim_ndentry __attribute__((unused));

static inline struct dentry *
kshim_dentry_new (const char *name, umode_t mode, struct dentry *parent, void *data,
                  const struct file_operations *fops, int is_dir)
{
  struct dentry *d;
  if (kshim_ndentry >= KSHIM_MAX_DENTRY) {
    hegel_fail ("kshim: debugfs dentry pool exhausted (raise KSHIM_MAX_DENTRY)");
    return NULL;
  }
  d = &kshim_dentry[kshim_ndentry++];
  memset (d, 0, sizeof (*d));
  snprintf (d->name, sizeof (d->name), "%s", name ? name : "");
  d->parent = parent;
  d->data = data;
  d->fops = fops;
  d->mode = mode;
  d->is_dir = is_dir;
  return d;
}

static inline void
kshim_debugfs_reset (void)
{
  kshim_ndentry = 0;
}

static inline struct dentry *
debugfs_create_file (const char *name, umode_t mode, struct dentry *parent, void *data,
                     const struct file_operations *fops)
{
  return kshim_dentry_new (name, mode, parent, data, fops, 0);
}

static inline struct dentry *
debugfs_create_dir (const char *name, struct dentry *parent)
{
  return kshim_dentry_new (name, 0755, parent, NULL, NULL, 1);
}

static inline void debugfs_remove_recursive (struct dentry *d) { (void)d; }
static inline bool debugfs_initialized (void) { return true; }

/* ---- ACPI ---- */
typedef struct { u8 b[16]; } guid_t;
union acpi_object { int type; };
static union acpi_object kshim_acpi_obj __attribute__((unused));
static int kshim_acpi_dsm_fail __attribute__((unused));
static int kshim_acpi_dsm_calls __attribute__((unused));

static inline int guid_parse (const char *uuid, guid_t *u) { (void)uuid; memset (u, 0, sizeof (*u)); return 0; }

static inline union acpi_object *
acpi_evaluate_dsm (acpi_handle handle, const guid_t *guid, u64 rev, u64 func,
                   union acpi_object *argv4)
{
  (void)handle; (void)guid; (void)rev; (void)func; (void)argv4;
  kshim_acpi_dsm_calls++;
  return kshim_acpi_dsm_fail ? NULL : &kshim_acpi_obj;
}
#define ACPI_HANDLE(dev) ((acpi_handle)0)
#define ACPI_FREE(obj)   ((void)(obj))

/* ---- kstrtox (semantics of lib/kstrtox.c) ---- */
static inline const char *
kshim_fixup_radix (const char *s, unsigned int *base)
{
  if (*base == 0) {
    if (s[0] == '0') {
      if (tolower ((unsigned char)s[1]) == 'x' && isxdigit ((unsigned char)s[2]))
        *base = 16;
      else
        *base = 8;
    } else {
      *base = 10;
    }
  }
  if (*base == 16 && s[0] == '0' && tolower ((unsigned char)s[1]) == 'x')
    s += 2;
  return s;
}

/* returns 0 / -EINVAL / -ERANGE, like _kstrtoull */
static inline int
kshim_kstrtoull_nosign (const char *s, unsigned int base, unsigned long long *res)
{
  unsigned long long acc = 0;
  unsigned int consumed = 0;
  int overflow = 0;

  s = kshim_fixup_radix (s, &base);
  for (;; s++, consumed++) {
    unsigned int c = (unsigned char)*s;
    unsigned int lc = (unsigned int)tolower ((int)c);
    unsigned int v;
    if (c >= '0' && c <= '9')
      v = c - '0';
    else if (lc >= 'a' && lc <= 'f')
      v = lc - 'a' + 10;
    else
      break;
    if (v >= base)
      break;
    if (!overflow) {
      if (__builtin_mul_overflow (acc, (unsigned long long)base, &acc) ||
          __builtin_add_overflow (acc, (unsigned long long)v, &acc)) {
        overflow = 1;
        acc = ULLONG_MAX;
      }
    }
  }
  if (overflow)
    return -ERANGE;
  if (consumed == 0)
    return -EINVAL;
  if (*s == '\n')
    s++;
  if (*s)
    return -EINVAL;
  *res = acc;
  return 0;
}

static inline int
kstrtoull (const char *s, unsigned int base, unsigned long long *res)
{
  if (s[0] == '+')
    s++;
  return kshim_kstrtoull_nosign (s, base, res);
}

static inline int
kstrtoul (const char *s, unsigned int base, unsigned long *res)
{
  return kstrtoull (s, base, (unsigned long long *)res);
}

static inline int
kstrtoll (const char *s, unsigned int base, long long *res)
{
  unsigned long long tmp;
  int rv;

  if (s[0] == '-') {
    rv = kshim_kstrtoull_nosign (s + 1, base, &tmp);
    if (rv < 0)
      return rv;
    if ((long long)(0ULL - tmp) > 0)
      return -ERANGE;
    *res = (long long)(0ULL - tmp);
  } else {
    rv = kstrtoull (s, base, &tmp);
    if (rv < 0)
      return rv;
    if ((long long)tmp < 0)
      return -ERANGE;
    *res = (long long)tmp;
  }
  return 0;
}

static inline int
kstrtouint (const char *s, unsigned int base, unsigned int *res)
{
  unsigned long long tmp;
  int rv = kstrtoull (s, base, &tmp);
  if (rv < 0)
    return rv;
  if (tmp != (unsigned int)tmp)
    return -ERANGE;
  *res = (unsigned int)tmp;
  return 0;
}

static inline int
kstrtoint (const char *s, unsigned int base, int *res)
{
  long long tmp;
  int rv = kstrtoll (s, base, &tmp);
  if (rv < 0)
    return rv;
  if (tmp != (int)tmp)
    return -ERANGE;
  *res = (int)tmp;
  return 0;
}

static inline int kstrtou32 (const char *s, unsigned int base, u32 *res) { return kstrtouint (s, base, res); }

/* ---- module parameters (kernel/params.c) ---- */
struct kernel_param;
struct kernel_param_ops {
  unsigned int flags;
  int (*set)(const char *val, const struct kernel_param *kp);
  int (*get)(char *buffer, const struct kernel_param *kp);
  void (*free)(void *arg);
};

struct kernel_param {
  const char *name;
  struct module *mod;
  const struct kernel_param_ops *ops;
  u16 perm;
  void *arg;
};

static inline int
param_set_int (const char *val, const struct kernel_param *kp)
{
  return kstrtoint (val, 0, (int *)kp->arg);
}

static inline int
param_get_int (char *buffer, const struct kernel_param *kp)
{
  return snprintf (buffer, 4096, "%i\n", *((int *)kp->arg));
}

/* ---- per-case reset of every shim pool ---- */
static inline void
kshim_reset_all (void)
{
  kshim_devm_release ();
  kshim_debugfs_reset ();
  kshim_acpi_dsm_fail = 0;
  kshim_acpi_dsm_calls = 0;
  memset (&kshim_mmio, 0, sizeof (kshim_mmio));
}

#endif /* HPRE_MAIN_KSHIM_H */
