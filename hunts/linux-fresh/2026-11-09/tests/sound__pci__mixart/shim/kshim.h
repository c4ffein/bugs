/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* kshim.h — the userspace stand-in for every kernel header the miXart driver
** (sound/pci/mixart/*.c) includes.  Each shim/linux/*.h and shim/sound/*.h
** just includes this file.
**
** What it models, beyond plain type and macro stand-ins:
**   - iomem: readl/writel/memcpy_toio/memcpy_fromio work on plain memory, but
**     every access is checked against the BARs the test registered with
**     kshim_iomem_add().  An access outside all of them is a test failure
**     (origin "kshim: iomem access outside every BAR") when kshim_iomem_fatal
**     is set (the default), else it is counted in kshim_iomem_oob and skipped
**     (reads return 0xffffffff, like a PCI master abort).
**   - device hooks: kshim_read_hook / kshim_write_hook run on every 32-bit
**     register access, so a test can model the embedded side.
**   - schedule_timeout: calls kshim_schedule_hook (the "embedded board answers
**     while the driver sleeps" point); without one it times out (returns 0).
**   - mutexes are checked: locking a held mutex or unlocking a free one fails.
**   - WARN_ON / snd_BUG_ON count into kshim_warn_count, and fail the test at
**     once when kshim_warn_fatal is set.
**   - ALSA controls created through snd_ctl_new1 + snd_ctl_add are recorded
**     in kshim_ctls[] so a test can find them by card and name.
** Little-endian host assumed (x86-64), as the night run's machine. */
#ifndef KSHIM_H
#define KSHIM_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <endian.h>
#include <sys/types.h>

#include "hegel_c.h"

#if __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "kshim.h assumes a little-endian host"
#endif

/* glibc's <endian.h> defines __BIG_ENDIAN (as 4321) on every host; the kernel
** defines it only on big-endian ones, and mixart_core.c tests #ifndef. */
#undef __BIG_ENDIAN
#ifndef __LITTLE_ENDIAN
#define __LITTLE_ENDIAN 1234
#endif
#ifdef HZ
#undef HZ
#endif

/* ---- basic types and attributes ---- */
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;
typedef u16 __be16;
typedef u32 __be32;
typedef u16 __le16;
typedef u32 __le32;
typedef u64 dma_addr_t;
typedef u64 resource_size_t;
typedef unsigned int gfp_t;

#define __iomem
#define __user
#define __force
#define __init
#define __exit
#define __packed            __attribute__((packed))
#define __maybe_unused      __attribute__((unused))
#define __always_unused     __attribute__((unused))
#define __free(x)
#define fallthrough         __attribute__((fallthrough))
#define likely(x)           __builtin_expect(!!(x), 1)
#define unlikely(x)         __builtin_expect(!!(x), 0)
#define ARRAY_SIZE(a)       (sizeof(a) / sizeof((a)[0]))
#define BUILD_BUG_ON(c)     ((void)sizeof(char[1 - 2 * !!(c)]))
#define EXPORT_SYMBOL(x)    extern int kshim_unused_decl
#define EXPORT_SYMBOL_GPL(x) extern int kshim_unused_decl
#define PAGE_SIZE           4096UL
#define PAGE_ALIGN(x)       (((x) + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1))
#define DMA_BIT_MASK(n)     (((n) == 64) ? ~0ULL : ((1ULL << (n)) - 1))
#define KBUILD_MODNAME      "snd_mixart"
#define THIS_MODULE         ((void *)0)
#define GFP_KERNEL          0u

#define KSHIM_CAT_(a, b) a##b
#define KSHIM_CAT(a, b)  KSHIM_CAT_(a, b)

/* ---- module boilerplate ---- */
#define MODULE_AUTHOR(x)            extern int kshim_unused_decl
#define MODULE_DESCRIPTION(x)       extern int kshim_unused_decl
#define MODULE_LICENSE(x)           extern int kshim_unused_decl
#define MODULE_FIRMWARE(x)          extern int kshim_unused_decl
#define MODULE_PARM_DESC(n, x)      extern int kshim_unused_decl
#define MODULE_DEVICE_TABLE(t, n)   extern int kshim_unused_decl
#define module_param_array(n, t, p, perm) extern int kshim_unused_decl

/* ---- byte order (little-endian host) ---- */
#define be32_to_cpu(x)  ((u32) __builtin_bswap32((u32) (x)))
#define cpu_to_be32(x)  ((__be32) __builtin_bswap32((u32) (x)))
#define be16_to_cpu(x)  ((u16) __builtin_bswap16((u16) (x)))
#define cpu_to_be16(x)  ((__be16) __builtin_bswap16((u16) (x)))
#define le32_to_cpu(x)  ((u32) (x))
#define cpu_to_le32(x)  ((__le32) (x))

/* ---- printing: never printed, but the arguments are type-checked ---- */
#define dev_err(dev, ...)   do { (void) sizeof(dev); if (0) printf(__VA_ARGS__); } while (0)
#define dev_warn(dev, ...)  do { (void) sizeof(dev); if (0) printf(__VA_ARGS__); } while (0)
#define dev_info(dev, ...)  do { (void) sizeof(dev); if (0) printf(__VA_ARGS__); } while (0)
#define dev_dbg(dev, ...)   do { (void) sizeof(dev); if (0) printf(__VA_ARGS__); } while (0)
#define pr_err(...)         do { if (0) printf(__VA_ARGS__); } while (0)
#define pr_debug(...)       do { if (0) printf(__VA_ARGS__); } while (0)

/* ---- WARN_ON / snd_BUG_ON ---- */
static int kshim_warn_count __attribute__((unused));
static int kshim_warn_fatal __attribute__((unused));

static inline int kshim_warn (int cond, const char * expr, const char * file, int line)
{
  if (cond) {
    kshim_warn_count++;
    if (kshim_warn_fatal) {
      char buf[400];
      snprintf (buf, sizeof buf, "kshim: WARN_ON(%s) at %s:%d", expr, file, line);
      hegel_fail_with_origin (buf, buf);
    }
  }
  return cond;
}
#define WARN_ON(c)    kshim_warn (!!(c), #c, __FILE__, __LINE__)
#define snd_BUG_ON(c) kshim_warn (!!(c), #c, __FILE__, __LINE__)
#define BUG_ON(c)     do { if (c) abort (); } while (0)

/* ---- memory ---- */
#define kmalloc(sz, f)          malloc (sz)
#define kzalloc(sz, f)          calloc (1, (sz))
#define kmalloc_obj(T, ...)     ((typeof(T) *) malloc (sizeof (T)))
#define kzalloc_obj(T, ...)     ((typeof(T) *) calloc (1, sizeof (T)))
#define kfree(p)                free ((void *) (p))
#define vmalloc(sz)             malloc (sz)
#define vfree(p)                free (p)

static inline size_t kshim_strscpy (char * dst, const char * src, size_t n)
{
  size_t l = strlen (src);
  if (n == 0) return 0;
  if (l >= n) l = n - 1;
  memcpy (dst, src, l);
  dst[l] = 0;
  return l;
}
#define strscpy(dst, src, ...) kshim_strscpy ((dst), (src), sizeof (dst))

/* ---- iomem, checked against the registered BARs ---- */
struct kshim_iomem_region { unsigned char * base; size_t size; };
static struct kshim_iomem_region kshim_iomem[4] __attribute__((unused));
static int kshim_n_iomem __attribute__((unused));
static int kshim_iomem_fatal __attribute__((unused)) = 1;
static int kshim_iomem_oob __attribute__((unused));
static void (*kshim_read_hook) (const volatile void * addr) __attribute__((unused));
static void (*kshim_write_hook) (volatile void * addr, u32 val) __attribute__((unused));

static inline void kshim_iomem_add (void * base, size_t size)
{
  if (kshim_n_iomem < 4) {
    kshim_iomem[kshim_n_iomem].base = base;
    kshim_iomem[kshim_n_iomem].size = size;
    kshim_n_iomem++;
  }
}

static inline int kshim_iomem_ok (const volatile void * p, size_t n)
{
  uintptr_t a = (uintptr_t) p;
  for (int i = 0; i < kshim_n_iomem; i++) {
    uintptr_t b = (uintptr_t) kshim_iomem[i].base;
    size_t    s = kshim_iomem[i].size;
    if (a >= b && n <= s && a - b <= s - n) return 1;
  }
  return 0;
}

/* Returns 1 when the access may proceed. */
static inline int kshim_iomem_check (const volatile void * p, size_t n, const char * what)
{
  if (kshim_iomem_ok (p, n)) return 1;
  kshim_iomem_oob++;
  if (kshim_iomem_fatal) {
    char buf[200];
    snprintf (buf, sizeof buf, "kshim: %s of %zu bytes at %p is outside every BAR", what, n,
              (const void *) p);
    hegel_fail_with_origin ("kshim: iomem access outside every BAR", buf);
  }
  return 0;
}

static inline u32 __raw_readl (const volatile void * addr)
{
  u32 v = 0xffffffffu;
  if (kshim_read_hook) kshim_read_hook (addr);
  if (kshim_iomem_check (addr, 4, "readl")) memcpy (&v, (const void *) addr, 4);
  return v;
}

static inline void __raw_writel (u32 v, volatile void * addr)
{
  if (kshim_iomem_check (addr, 4, "writel")) memcpy ((void *) addr, &v, 4);
  if (kshim_write_hook) kshim_write_hook (addr, v);
}

#define readl(a)      __raw_readl (a)
#define writel(v, a)  __raw_writel ((v), (a))

static inline void memcpy_toio (volatile void * dst, const void * src, size_t n)
{
  if (n && kshim_iomem_check (dst, n, "memcpy_toio")) memcpy ((void *) dst, src, n);
}

static inline void memcpy_fromio (void * dst, const volatile void * src, size_t n)
{
  if (n && kshim_iomem_check (src, n, "memcpy_fromio")) memcpy (dst, (const void *) src, n);
}

static inline int copy_to_user_fromio (void * dst, const volatile void * src, size_t n)
{
  if (n && !kshim_iomem_check (src, n, "copy_to_user_fromio")) return 1;
  if (n) memcpy (dst, (const void *) src, n);
  return 0;
}

static inline void iounmap (volatile void * p) { (void) p; }

/* ---- time, scheduling, wait queues ---- */
#define HZ 1000
static unsigned long jiffies __attribute__((unused));
static long (*kshim_schedule_hook) (long timeout) __attribute__((unused));
static int kshim_wakeups __attribute__((unused));

#define time_after(a, b)     ((long) ((b) - (a)) < 0)
#define time_before(a, b)    time_after (b, a)
#define time_after_eq(a, b)  ((long) ((a) - (b)) >= 0)

static inline void cond_resched (void) { jiffies++; }

static inline long schedule_timeout (long t)
{
  jiffies++;
  return kshim_schedule_hook ? kshim_schedule_hook (t) : 0;
}
static inline long schedule_timeout_uninterruptible (long t) { return schedule_timeout (t); }

typedef struct { int dummy; } wait_queue_head_t;
typedef struct { int dummy; } wait_queue_entry_t;
#define current                         ((void *) 0)
#define TASK_UNINTERRUPTIBLE            2
#define TASK_RUNNING                    0
#define set_current_state(s)            ((void) (s))
#define init_waitqueue_entry(w, t)      ((void) (w), (void) (t))
#define init_waitqueue_head(q)          ((void) (q))
#define add_wait_queue(q, w)            ((void) (q), (void) (w))
#define remove_wait_queue(q, w)         ((void) (q), (void) (w))
#define wake_up(q)                      ((void) (q), kshim_wakeups++)

/* ---- atomics ---- */
typedef struct { int counter; } atomic_t;
#define atomic_read(v)     ((v)->counter)
#define atomic_set(v, i)   ((v)->counter = (i))
#define atomic_inc(v)      ((void) ((v)->counter++))
#define atomic_dec(v)      ((void) ((v)->counter--))

/* ---- mutexes (checked) and guards ---- */
struct mutex { int held; };

static inline void mutex_init (struct mutex * m) { m->held = 0; }
static inline void mutex_lock (struct mutex * m)
{
  if (m->held)
    hegel_fail_with_origin ("kshim: mutex_lock on a held mutex",
                            "kshim: mutex_lock on a mutex already held (self-deadlock)");
  m->held = 1;
}
static inline void mutex_unlock (struct mutex * m)
{
  if (!m->held)
    hegel_fail_with_origin ("kshim: mutex_unlock on a free mutex",
                            "kshim: mutex_unlock on a mutex that is not held");
  m->held = 0;
}
static inline void kshim_guard_release (struct mutex ** m) { if (*m) mutex_unlock (*m); }
static inline struct mutex * kshim_guard_acquire (struct mutex * m) { mutex_lock (m); return m; }

/* guard(mutex)(&m);  ->  a scope-long lock released by a cleanup attribute */
#define guard(type) kshim_guard_ (__COUNTER__)
#define kshim_guard_(n) kshim_guard__ (n)
#define kshim_guard__(n) \
  struct mutex * KSHIM_CAT (kshim_guard_v, n) \
    __attribute__((cleanup (kshim_guard_release), unused)) = kshim_guard_acquire

/* scoped_guard(mutex, &m) { ... } */
#define scoped_guard(type, lock) kshim_sguard_ (lock, __COUNTER__)
#define kshim_sguard_(lock, n) kshim_sguard__ (lock, n)
#define kshim_sguard__(lock, n) \
  for (struct mutex * KSHIM_CAT (kshim_sg, n) __attribute__((cleanup (kshim_guard_release))) = \
         kshim_guard_acquire (lock), \
       * KSHIM_CAT (kshim_sgd, n) = (struct mutex *) 1; \
       KSHIM_CAT (kshim_sgd, n); KSHIM_CAT (kshim_sgd, n) = NULL)

/* ---- interrupts ---- */
typedef enum { IRQ_NONE = 0, IRQ_HANDLED = 1, IRQ_WAKE_THREAD = 2 } irqreturn_t;
typedef irqreturn_t (*irq_handler_t) (int, void *);
#define IRQF_SHARED 0x80
static inline int request_threaded_irq (unsigned int irq, irq_handler_t h, irq_handler_t t,
                                        unsigned long flags, const char * name, void * dev)
{ (void) irq; (void) h; (void) t; (void) flags; (void) name; (void) dev; return 0; }
static inline void free_irq (unsigned int irq, void * dev) { (void) irq; (void) dev; }

/* ---- devices, PCI ---- */
struct device { int dummy; };
struct resource { int dummy; };
struct file;
struct module;

struct pci_dev {
  struct device dev;
  unsigned int  irq;
  void *        drvdata;
};
struct pci_device_id {
  u32 vendor, device, subvendor, subdevice, class, class_mask;
  unsigned long driver_data;
};
#define PCI_VENDOR_ID_MOTOROLA 0x1057
#define PCI_ANY_ID (~0u)
#define PCI_VDEVICE(v, d) .vendor = PCI_VENDOR_ID_##v, .device = (d), \
                          .subvendor = PCI_ANY_ID, .subdevice = PCI_ANY_ID
struct pci_driver {
  const char * name;
  const struct pci_device_id * id_table;
  int  (*probe)  (struct pci_dev *, const struct pci_device_id *);
  void (*remove) (struct pci_dev *);
};
#define module_pci_driver(d) \
  static struct pci_driver * kshim_drv_ref __attribute__((unused)) = &(d)

static inline int  pci_enable_device (struct pci_dev * p) { (void) p; return 0; }
static inline void pci_disable_device (struct pci_dev * p) { (void) p; }
static inline void pci_set_master (struct pci_dev * p) { (void) p; }
static inline int  pci_request_regions (struct pci_dev * p, const char * n) { (void) p; (void) n; return 0; }
static inline void pci_release_regions (struct pci_dev * p) { (void) p; }
static inline resource_size_t pci_resource_start (struct pci_dev * p, int bar) { (void) p; return 0xf0000000u + (resource_size_t) bar * 0x1000000u; }
static inline void * pci_ioremap_bar (struct pci_dev * p, int bar) { (void) p; (void) bar; return NULL; }
static inline void   pci_set_drvdata (struct pci_dev * p, void * d) { p->drvdata = d; }
static inline void * pci_get_drvdata (struct pci_dev * p) { return p->drvdata; }
static inline int    dma_set_mask (struct device * d, u64 m) { (void) d; (void) m; return 0; }

/* ---- firmware ---- */
struct firmware { size_t size; const u8 * data; };
static int (*kshim_request_firmware_hook) (const struct firmware ** fw, const char * name)
  __attribute__((unused));
static inline int request_firmware (const struct firmware ** fw, const char * name,
                                    struct device * dev)
{
  (void) dev;
  *fw = NULL;
  return kshim_request_firmware_hook ? kshim_request_firmware_hook (fw, name) : -ENOENT;
}
static inline void release_firmware (const struct firmware * fw) { (void) fw; }

/* ---- ALSA core ---- */
#define SNDRV_CARDS 8
struct snd_card {
  struct device * dev;
  int  number;
  int  sync_irq;
  char driver[16];
  char shortname[32];
  char longname[80];
};
struct snd_device { void * device_data; };
struct snd_device_ops { int (*dev_free) (struct snd_device *); };
#define SNDRV_DEV_LOWLEVEL 0x1000
struct snd_hwdep { int dummy; };

static int kshim_card_registers __attribute__((unused));
static inline int snd_card_register (struct snd_card * c) { (void) c; kshim_card_registers++; return 0; }
static inline int snd_card_new (struct device * parent, int idx, const char * xid,
                                struct module * m, int extra, struct snd_card ** out)
{
  (void) parent; (void) idx; (void) xid; (void) m; (void) extra;
  *out = calloc (1, sizeof **out);
  return *out ? 0 : -ENOMEM;
}
static inline int snd_card_free (struct snd_card * c) { free (c); return 0; }
static inline int snd_device_new (struct snd_card * c, int type, void * data,
                                  const struct snd_device_ops * ops)
{ (void) c; (void) type; (void) data; (void) ops; return 0; }

/* DMA buffers */
#define SNDRV_DMA_TYPE_DEV 2
struct snd_dma_buffer {
  struct device * dev_;
  unsigned char * area;
  dma_addr_t      addr;
  size_t          bytes;
};
static inline int snd_dma_alloc_pages (int type, struct device * dev, size_t size,
                                       struct snd_dma_buffer * b)
{
  (void) type; (void) dev;
  b->area = calloc (1, size);
  b->addr = 0x10000000u;
  b->bytes = size;
  return b->area ? 0 : -ENOMEM;
}
static inline void snd_dma_free_pages (struct snd_dma_buffer * b) { free (b->area); b->area = NULL; }

/* ---- ALSA PCM ---- */
typedef unsigned long snd_pcm_uframes_t;
typedef long          snd_pcm_sframes_t;
typedef int           snd_pcm_format_t;

#define SNDRV_PCM_FORMAT_S8         0
#define SNDRV_PCM_FORMAT_U8         1
#define SNDRV_PCM_FORMAT_S16_LE     2
#define SNDRV_PCM_FORMAT_S16_BE     3
#define SNDRV_PCM_FORMAT_FLOAT_LE   14
#define SNDRV_PCM_FORMAT_FLOAT_BE   15
#define SNDRV_PCM_FORMAT_S24_3LE    32
#define SNDRV_PCM_FORMAT_S24_3BE    33
#define SNDRV_PCM_FMTBIT_U8         (1ULL << SNDRV_PCM_FORMAT_U8)
#define SNDRV_PCM_FMTBIT_S16_LE     (1ULL << SNDRV_PCM_FORMAT_S16_LE)
#define SNDRV_PCM_FMTBIT_S16_BE     (1ULL << SNDRV_PCM_FORMAT_S16_BE)
#define SNDRV_PCM_FMTBIT_FLOAT_LE   (1ULL << SNDRV_PCM_FORMAT_FLOAT_LE)
#define SNDRV_PCM_FMTBIT_FLOAT_BE   (1ULL << SNDRV_PCM_FORMAT_FLOAT_BE)
#define SNDRV_PCM_FMTBIT_S24_3LE    (1ULL << SNDRV_PCM_FORMAT_S24_3LE)
#define SNDRV_PCM_FMTBIT_S24_3BE    (1ULL << SNDRV_PCM_FORMAT_S24_3BE)

#define SNDRV_PCM_RATE_8000         (1U << 1)
#define SNDRV_PCM_RATE_32000        (1U << 6)
#define SNDRV_PCM_RATE_44100        (1U << 7)
#define SNDRV_PCM_RATE_48000        (1U << 8)
#define SNDRV_PCM_RATE_CONTINUOUS   (1U << 30)
#define SNDRV_PCM_RATE_8000_48000   (0x1feU)

#define SNDRV_PCM_INFO_MMAP         0x00000001
#define SNDRV_PCM_INFO_MMAP_VALID   0x00000002
#define SNDRV_PCM_INFO_INTERLEAVED  0x00000100
#define SNDRV_PCM_INFO_PAUSE        0x00080000

#define SNDRV_PCM_STREAM_PLAYBACK   0
#define SNDRV_PCM_STREAM_CAPTURE    1

#define SNDRV_PCM_TRIGGER_STOP          0
#define SNDRV_PCM_TRIGGER_START         1
#define SNDRV_PCM_TRIGGER_PAUSE_PUSH    3
#define SNDRV_PCM_TRIGGER_PAUSE_RELEASE 4

#define SNDRV_PCM_HW_PARAM_PERIOD_BYTES 9
#define SNDRV_PCM_HW_PARAM_BUFFER_SIZE  17

struct snd_pcm_hardware {
  unsigned int info;
  u64          formats;
  unsigned int rates;
  unsigned int rate_min, rate_max;
  unsigned int channels_min, channels_max;
  size_t       buffer_bytes_max;
  size_t       period_bytes_min, period_bytes_max;
  unsigned int periods_min, periods_max;
  size_t       fifo_size;
};

struct snd_pcm_runtime {
  struct snd_pcm_hardware hw;
  snd_pcm_uframes_t period_size;
  unsigned int      periods;
  unsigned int      rate;
  unsigned int      channels;
  void *            private_data;
  unsigned int      buffer_changed : 1;
  dma_addr_t        dma_addr;
  size_t            dma_bytes;
};

struct snd_pcm {
  struct snd_card * card;
  void *            private_data;
  unsigned int      info_flags;
  bool              nonatomic;
  int               device;
  char              name[80];
};

struct snd_pcm_substream {
  struct snd_pcm *         pcm;
  struct snd_pcm_runtime * runtime;
  void *                   private_data;
  int                      number;
  int                      stream;
};

struct snd_pcm_hw_params { unsigned int channels; snd_pcm_format_t format; };
static inline unsigned int     params_channels (const struct snd_pcm_hw_params * p) { return p->channels; }
static inline snd_pcm_format_t params_format   (const struct snd_pcm_hw_params * p) { return p->format; }

struct snd_pcm_ops {
  int (*open)      (struct snd_pcm_substream *);
  int (*close)     (struct snd_pcm_substream *);
  int (*prepare)   (struct snd_pcm_substream *);
  int (*hw_params) (struct snd_pcm_substream *, struct snd_pcm_hw_params *);
  int (*hw_free)   (struct snd_pcm_substream *);
  int (*trigger)   (struct snd_pcm_substream *, int);
  snd_pcm_uframes_t (*pointer) (struct snd_pcm_substream *);
};

#define snd_pcm_substream_chip(s) ((s)->private_data)
#define snd_pcm_chip(p)           ((p)->private_data)

static int kshim_period_elapsed __attribute__((unused));
static void (*kshim_period_elapsed_hook) (struct snd_pcm_substream *) __attribute__((unused));
static inline void snd_pcm_period_elapsed (struct snd_pcm_substream * s)
{
  kshim_period_elapsed++;
  if (kshim_period_elapsed_hook) kshim_period_elapsed_hook (s);
}
static inline int snd_pcm_hw_constraint_step (struct snd_pcm_runtime * r, unsigned int cond,
                                              int var, unsigned long step)
{ (void) r; (void) cond; (void) var; (void) step; return 0; }

static const struct snd_pcm_ops * kshim_pcm_ops[2] __attribute__((unused));
static inline void snd_pcm_set_ops (struct snd_pcm * pcm, int dir, const struct snd_pcm_ops * ops)
{ (void) pcm; if (dir == 0 || dir == 1) kshim_pcm_ops[dir] = ops; }
static inline int snd_pcm_new (struct snd_card * card, const char * id, int device,
                               int playback_count, int capture_count, struct snd_pcm ** out)
{
  (void) id; (void) playback_count; (void) capture_count;
  *out = calloc (1, sizeof **out);
  if (!*out) return -ENOMEM;
  (*out)->card = card;
  (*out)->device = device;
  return 0;
}
static inline void snd_pcm_set_managed_buffer_all (struct snd_pcm * pcm, int type,
                                                   struct device * dev, size_t size, size_t max)
{ (void) pcm; (void) type; (void) dev; (void) size; (void) max; }

/* ---- ALSA controls ---- */
#define SNDRV_CTL_ELEM_TYPE_BOOLEAN   1
#define SNDRV_CTL_ELEM_TYPE_INTEGER   2
#define SNDRV_CTL_ELEM_IFACE_MIXER    2
#define SNDRV_CTL_ELEM_ACCESS_READ      (1 << 0)
#define SNDRV_CTL_ELEM_ACCESS_WRITE     (1 << 1)
#define SNDRV_CTL_ELEM_ACCESS_READWRITE (SNDRV_CTL_ELEM_ACCESS_READ | SNDRV_CTL_ELEM_ACCESS_WRITE)
#define SNDRV_CTL_ELEM_ACCESS_TLV_READ  (1 << 4)

struct snd_ctl_elem_id {
  unsigned int numid;
  int          iface;
  unsigned int device, subdevice;
  char         name[44];
  unsigned int idx_;          /* the kernel's "index" (renamed: <strings.h> index()) */
};
struct snd_ctl_elem_value {
  struct snd_ctl_elem_id id;
  union { struct { long value[128]; } integer; } value;
};
struct snd_ctl_elem_info {
  struct snd_ctl_elem_id id;
  int          type;
  unsigned int access;
  unsigned int count;
  union { struct { long min, max, step; } integer; } value;
};

struct snd_kcontrol;
typedef int (snd_kcontrol_info_t) (struct snd_kcontrol *, struct snd_ctl_elem_info *);
typedef int (snd_kcontrol_get_t)  (struct snd_kcontrol *, struct snd_ctl_elem_value *);
typedef int (snd_kcontrol_put_t)  (struct snd_kcontrol *, struct snd_ctl_elem_value *);

struct snd_kcontrol_new {
  int                   iface;
  unsigned int          device, subdevice;
  const char *          name;
  unsigned int          index_;
  unsigned int          access;
  unsigned int          count;
  snd_kcontrol_info_t * info;
  snd_kcontrol_get_t *  get;
  snd_kcontrol_put_t *  put;
  union { void * c; const unsigned int * p; } tlv;
  unsigned long         private_value;
};

struct snd_kcontrol {
  struct snd_ctl_elem_id id;
  unsigned int          count;
  const char *          name;
  unsigned int          access;
  snd_kcontrol_info_t * info;
  snd_kcontrol_get_t *  get;
  snd_kcontrol_put_t *  put;
  const unsigned int *  tlv;
  unsigned long         private_value;
  void *                private_data;
};

#define snd_kcontrol_chip(k) ((k)->private_data)

static inline unsigned int snd_ctl_get_ioffidx (struct snd_kcontrol * k, struct snd_ctl_elem_id * id)
{
  return id->idx_ - k->id.idx_;
}

static inline struct snd_kcontrol * snd_ctl_new1 (const struct snd_kcontrol_new * n, void * priv)
{
  struct snd_kcontrol * k = calloc (1, sizeof *k);
  if (!k) return NULL;
  k->count = n->count ? n->count : 1;
  k->name = n->name;
  if (n->name) kshim_strscpy (k->id.name, n->name, sizeof k->id.name);
  k->id.iface = n->iface;
  k->id.idx_ = n->index_;
  k->access = n->access;
  k->info = n->info;
  k->get = n->get;
  k->put = n->put;
  k->tlv = n->tlv.p;
  k->private_value = n->private_value;
  k->private_data = priv;
  return k;
}

#define KSHIM_MAX_CTLS 256
struct kshim_ctl { struct snd_card * card; struct snd_kcontrol * k; };
static struct kshim_ctl kshim_ctls[KSHIM_MAX_CTLS] __attribute__((unused));
static int kshim_n_ctls __attribute__((unused));

static inline int snd_ctl_add (struct snd_card * card, struct snd_kcontrol * k)
{
  if (!k) return -ENOMEM;
  if (kshim_n_ctls >= KSHIM_MAX_CTLS) return -ENOMEM;
  kshim_ctls[kshim_n_ctls].card = card;
  kshim_ctls[kshim_n_ctls].k = k;
  kshim_n_ctls++;
  return 0;
}

static inline struct snd_kcontrol * kshim_find_ctl (struct snd_card * card, const char * name)
{
  for (int i = 0; i < kshim_n_ctls; i++)
    if (kshim_ctls[i].card == card && kshim_ctls[i].k->name
        && strcmp (kshim_ctls[i].k->name, name) == 0)
      return kshim_ctls[i].k;
  return NULL;
}

static inline int snd_ctl_boolean_stereo_info (struct snd_kcontrol * k, struct snd_ctl_elem_info * u)
{
  (void) k;
  u->type = SNDRV_CTL_ELEM_TYPE_BOOLEAN;
  u->count = 2;
  u->value.integer.min = 0;
  u->value.integer.max = 1;
  return 0;
}

/* ---- TLV ---- */
#define SNDRV_CTL_TLVT_DB_SCALE 1
#define DECLARE_TLV_DB_SCALE(name, min, step, mute) \
  unsigned int name[] = { SNDRV_CTL_TLVT_DB_SCALE, 2 * sizeof (unsigned int), \
                          (unsigned int) (min), \
                          ((unsigned int) (step) & 0xffff) | ((mute) ? 0x10000 : 0) }

/* ---- ALSA proc (info) ---- */
#define SNDRV_INFO_CONTENT_TEXT 0
#define SNDRV_INFO_CONTENT_DATA 1
struct snd_info_buffer { int dummy; };
struct snd_info_entry;
struct snd_info_entry_ops {
  ssize_t (*read) (struct snd_info_entry *, void *, struct file *, char *, size_t, loff_t);
};
struct snd_info_entry {
  int    content;
  void * private_data;
  union { const struct snd_info_entry_ops * ops; } c;
  size_t size;
};
static struct snd_info_entry * kshim_proc_entries[8] __attribute__((unused));
static int kshim_n_proc __attribute__((unused));
static inline int snd_card_proc_new (struct snd_card * c, const char * name,
                                     struct snd_info_entry ** out)
{
  (void) c; (void) name;
  *out = calloc (1, sizeof **out);
  if (!*out) return -ENOMEM;
  if (kshim_n_proc < 8) kshim_proc_entries[kshim_n_proc++] = *out;
  return 0;
}
static inline int snd_card_ro_proc_new (struct snd_card * c, const char * name, void * priv,
                                        void (*read) (struct snd_info_entry *,
                                                      struct snd_info_buffer *))
{ (void) c; (void) name; (void) priv; (void) read; return 0; }
static inline int snd_iprintf (struct snd_info_buffer * b, const char * fmt, ...)
{ (void) b; (void) fmt; return 0; }

#endif /* KSHIM_H */
