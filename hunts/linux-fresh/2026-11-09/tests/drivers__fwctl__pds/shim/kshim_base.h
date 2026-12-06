/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-ins for the kernel facilities drivers/fwctl/pds/main.c uses.
** Every allocation / DMA mapping is counted so tests can check balance, and
** every failable call goes through kshim_fault() so a test can make the N-th
** one fail (error-path coverage). */
#ifndef KSHIM_BASE_H
#define KSHIM_BASE_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdarg.h>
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
typedef uint16_t __le16;
typedef uint32_t __le32;
typedef uint64_t __le64;
typedef uint16_t __be16;
typedef uint32_t __be32;
typedef uint64_t __be64;
typedef __u64 __aligned_u64 __attribute__((aligned(8)));
typedef u64 dma_addr_t;
typedef unsigned int gfp_t;

/* ---- compiler / bits ---- */
#define __packed            __attribute__((packed))
#define __counted_by_le(x)
#define __counted_by(x)
#define __user
#define __iomem
#define __force
#define __maybe_unused      __attribute__((unused))
#define likely(x)           __builtin_expect(!!(x), 1)
#define unlikely(x)         __builtin_expect(!!(x), 0)
#ifdef static_assert
#undef static_assert
#endif
#define static_assert(expr, ...) _Static_assert(expr, #expr)

#define BIT(n)              (1UL << (n))
#define BIT_ULL(n)          (1ULL << (n))
#define GENMASK(h, l)       (((~0UL) - (1UL << (l)) + 1) & (~0UL >> (63 - (h))))
#define FIELD_GET(mask, reg) \
  ((typeof (mask)) (((reg) & (mask)) >> __builtin_ctzll (mask)))
#define FIELD_PREP(mask, val) \
  ((typeof (mask)) (((typeof (mask)) (val) << __builtin_ctzll (mask)) & (mask)))

#define container_of(ptr, type, member) \
  ((type *) ((char *) (ptr) - offsetof (type, member)))

#define cpu_to_le16(x) ((u16) (x))
#define cpu_to_le32(x) ((u32) (x))
#define cpu_to_le64(x) ((u64) (x))
#define le16_to_cpu(x) ((u16) (x))
#define le32_to_cpu(x) ((u32) (x))
#define le64_to_cpu(x) ((u64) (x))

#define PAGE_SIZE   4096UL
#define GFP_KERNEL  0u

/* ---- error pointers ---- */
#define MAX_ERRNO 4095
static inline void *ERR_PTR (long e) { return (void *) e; }
static inline long PTR_ERR (const void *p) { return (long) p; }
static inline bool IS_ERR (const void *p)
{
  return (unsigned long) p >= (unsigned long) -MAX_ERRNO;
}
static inline bool IS_ERR_OR_NULL (const void *p) { return !p || IS_ERR (p); }

/* ---- fault injection + accounting ---- */
static int kshim_fault_at = -1;    /* index of the failable call that fails; -1: none */
static int kshim_fault_count;      /* failable calls so far */
static int kshim_live_kmalloc;     /* kmalloc/kzalloc/memdup blocks not yet kfree'd */
static int kshim_live_vmalloc;
static int kshim_live_fwctl;
static int kshim_warns;            /* WARN_ON hits */
static int kshim_mutex_live;

static inline bool kshim_fault (void)
{
  return kshim_fault_count++ == kshim_fault_at;
}

static inline void kshim_reset (int fault_at)
{
  kshim_fault_at = fault_at;
  kshim_fault_count = 0;
  kshim_live_kmalloc = 0;
  kshim_live_vmalloc = 0;
  kshim_live_fwctl = 0;
  kshim_warns = 0;
  kshim_mutex_live = 0;
}

#define WARN_ON(cond)      ({ int _w = !!(cond); if (_w) kshim_warns++; _w; })
#define WARN_ON_ONCE(cond) WARN_ON (cond)
#define BUG_ON(cond)       do { if (cond) abort (); } while (0)

/* ---- logging ---- */
static inline void kshim_log (const void *dev, const char *fmt, ...)
{
  (void) dev; (void) fmt;
}
#define dev_err(dev, ...)   kshim_log ((dev), __VA_ARGS__)
#define dev_warn(dev, ...)  kshim_log ((dev), __VA_ARGS__)
#define dev_info(dev, ...)  kshim_log ((dev), __VA_ARGS__)
#define dev_dbg(dev, ...)   kshim_log ((dev), __VA_ARGS__)
static inline int kshim_err_probe (const void *dev, int err, const char *fmt, ...)
{
  (void) dev; (void) fmt;
  return err;
}
#define dev_err_probe(dev, err, ...) kshim_err_probe ((dev), (err), __VA_ARGS__)
#define DUMP_PREFIX_NONE   0
#define DUMP_PREFIX_OFFSET 2
#define dynamic_hex_dump(...) do { } while (0)

/* ---- heap ---- */
static inline void *kmalloc (size_t n, gfp_t g)
{
  (void) g;
  if (kshim_fault ())
    return NULL;
  void *p = malloc (n ? n : 1);
  if (p)
    kshim_live_kmalloc++;
  return p;
}
static inline void *kzalloc (size_t n, gfp_t g)
{
  void *p = kmalloc (n, g);
  if (p)
    memset (p, 0, n);
  return p;
}
static inline void kfree (const void *p)
{
  if (!p)
    return;
  BUG_ON (IS_ERR (p));
  kshim_live_kmalloc--;
  free ((void *) p);
}
#define kzalloc_obj(obj, ...) ((typeof (&(obj))) kzalloc (sizeof (obj), GFP_KERNEL))

/* vmalloc: the kernel's __vmalloc_node_range warns and fails on size 0
** (mm/vmalloc.c, WARN_ON_ONCE(!size)); vcalloc fails on overflow. */
static inline void *vcalloc (size_t n, size_t size)
{
  size_t bytes;
  if (__builtin_mul_overflow (n, size, &bytes))
    return NULL;
  if (WARN_ON_ONCE (!bytes))
    return NULL;
  if (kshim_fault ())
    return NULL;
  void *p = calloc (1, bytes);
  if (p)
    kshim_live_vmalloc++;
  return p;
}
static inline void vfree (const void *p)
{
  if (!p)
    return;
  kshim_live_vmalloc--;
  free ((void *) p);
}

/* ---- user copies (user pointers are plain pointers here) ---- */
#define u64_to_user_ptr(x) ((void *) (uintptr_t) (x))
static inline void *memdup_user (const void *src, size_t len)
{
  if (kshim_fault ())
    return ERR_PTR (-EFAULT);
  void *p = kmalloc (len, GFP_KERNEL);
  if (!p)
    return ERR_PTR (-ENOMEM);
  if (len)
    memcpy (p, src, len);
  return p;
}
static inline unsigned long copy_to_user (void *dst, const void *src, unsigned long n)
{
  if (kshim_fault ())
    return n;
  if (n)
    memcpy (dst, src, n);
  return 0;
}

/* ---- mutex ---- */
struct mutex { int init; int locked; };
static inline void mutex_init (struct mutex *m)
{
  m->init = 1; m->locked = 0; kshim_mutex_live++;
}
static inline void mutex_destroy (struct mutex *m)
{
  if (!m->init || m->locked)
    hegel_fail ("mutex_destroy on an uninitialised or held mutex");
  m->init = 0; kshim_mutex_live--;
}
static inline void mutex_lock (struct mutex *m)
{
  if (!m->init)
    hegel_fail ("mutex_lock on an uninitialised mutex");
  if (m->locked)
    hegel_fail ("mutex_lock: self-deadlock (already held)");
  m->locked = 1;
}
static inline void mutex_unlock (struct mutex *m)
{
  if (!m->locked)
    hegel_fail ("mutex_unlock of a mutex not held");
  m->locked = 0;
}

/* ---- devices ---- */
struct device {
  struct device *parent;
  void *driver_data;
};
struct pci_dev { struct device dev; };
struct notifier_block { int dummy; };

/* ---- DMA: an IOMMU-like table; addresses are IOVAs, never pointers ---- */
enum dma_data_direction {
  DMA_BIDIRECTIONAL = 0, DMA_TO_DEVICE = 1, DMA_FROM_DEVICE = 2, DMA_NONE = 3,
};
#define DMA_MAPPING_ERROR (~(dma_addr_t) 0)
#define KSHIM_DMA_SLOTS 256

struct kshim_dma {
  int used;
  int coherent;
  void *cpu;
  dma_addr_t iova;
  size_t size;
  int dir;
};
static struct kshim_dma kshim_dma_tab[KSHIM_DMA_SLOTS];
static dma_addr_t kshim_next_iova = 0x100000;
static int kshim_zero_iova_next;   /* if set, the next dma_map_single gets IOVA 0 */
static int kshim_dma_errors;       /* bad unmap/free: wrong size, unknown address */

static inline void kshim_dma_reset (void)
{
  memset (kshim_dma_tab, 0, sizeof kshim_dma_tab);
  kshim_next_iova = 0x100000;
  kshim_zero_iova_next = 0;
  kshim_dma_errors = 0;
}
static inline int kshim_dma_live (int coherent)
{
  int n = 0;
  for (int i = 0; i < KSHIM_DMA_SLOTS; i++)
    if (kshim_dma_tab[i].used && kshim_dma_tab[i].coherent == coherent)
      n++;
  return n;
}
static inline struct kshim_dma *kshim_dma_add (void *cpu, size_t size, int dir, int coherent,
                                               dma_addr_t iova)
{
  for (int i = 0; i < KSHIM_DMA_SLOTS; i++)
    if (!kshim_dma_tab[i].used) {
      kshim_dma_tab[i] = (struct kshim_dma) {
        .used = 1, .coherent = coherent, .cpu = cpu, .iova = iova, .size = size, .dir = dir,
      };
      return &kshim_dma_tab[i];
    }
  hegel_health_fail ("kshim: DMA table full");
  return NULL;
}
static inline struct kshim_dma *kshim_dma_find (dma_addr_t iova)
{
  for (int i = 0; i < KSHIM_DMA_SLOTS; i++)
    if (kshim_dma_tab[i].used && kshim_dma_tab[i].iova == iova)
      return &kshim_dma_tab[i];
  return NULL;
}
/* Device-side view: translate [iova, iova+len) to a CPU pointer, or NULL if
** that range is not inside one live mapping (the device would fault). */
static inline void *kshim_dma_xlate (dma_addr_t iova, size_t len)
{
  for (int i = 0; i < KSHIM_DMA_SLOTS; i++) {
    struct kshim_dma *d = &kshim_dma_tab[i];
    if (d->used && iova >= d->iova && iova - d->iova <= d->size
        && len <= d->size - (iova - d->iova))
      return (char *) d->cpu + (iova - d->iova);
  }
  return NULL;
}

static inline void *dma_alloc_coherent (struct device *dev, size_t size, dma_addr_t *pa, gfp_t g)
{
  (void) dev; (void) g;
  if (kshim_fault ())
    return NULL;
  void *p = calloc (1, size);
  if (!p)
    return NULL;
  dma_addr_t iova = kshim_next_iova;
  kshim_next_iova += (size + 0xfffff) & ~(dma_addr_t) 0xfffff;
  kshim_dma_add (p, size, DMA_BIDIRECTIONAL, 1, iova);
  *pa = iova;
  return p;
}
static inline void dma_free_coherent (struct device *dev, size_t size, void *cpu, dma_addr_t pa)
{
  (void) dev;
  struct kshim_dma *d = kshim_dma_find (pa);
  if (!d || !d->coherent || d->cpu != cpu || d->size != size) {
    kshim_dma_errors++;
    return;
  }
  free (d->cpu);
  d->used = 0;
}
static inline dma_addr_t dma_map_single (struct device *dev, void *cpu, size_t size, int dir)
{
  (void) dev;
  if (kshim_fault ())
    return DMA_MAPPING_ERROR;
  dma_addr_t iova;
  if (kshim_zero_iova_next) {
    /* IOVA / bus address 0 is a valid mapping on some platforms. */
    kshim_zero_iova_next = 0;
    iova = 0;
  } else {
    iova = kshim_next_iova;
    kshim_next_iova += (size + 0xfffff) & ~(dma_addr_t) 0xfffff;
  }
  kshim_dma_add (cpu, size, dir, 0, iova);
  return iova;
}
static inline void dma_unmap_single (struct device *dev, dma_addr_t a, size_t size, int dir)
{
  (void) dev;
  struct kshim_dma *d = kshim_dma_find (a);
  if (!d || d->coherent || d->size != size || d->dir != dir) {
    kshim_dma_errors++;
    return;
  }
  d->used = 0;
}
static inline int dma_mapping_error (struct device *dev, dma_addr_t a)
{
  (void) dev;
  return a == DMA_MAPPING_ERROR ? -ENOMEM : 0;
}

#endif /* KSHIM_BASE_H */
