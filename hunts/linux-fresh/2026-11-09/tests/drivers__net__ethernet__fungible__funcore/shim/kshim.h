/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* kshim.h — the kernel vocabulary fun_queue.c (Fungible funcore) needs in
** userspace.
**
** DMA is identity-mapped: a "DMA address" is the CPU address, so a test
** playing the device writes through the very addresses the driver gave it
** and ASan sees any write outside what the driver allocated.  Pages are
** PAGE_SIZE-aligned heap blocks (struct page * is the block itself).
** Endianness helpers are real (the device structures are big-endian).
** Allocation failures can be injected (kshim_fail_alloc_after). */

#ifndef KSHIM_H
#define KSHIM_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <limits.h>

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
typedef uint16_t __be16;
typedef uint32_t __be32;
typedef uint64_t __be64;
typedef u64 dma_addr_t;
typedef unsigned int gfp_t;
typedef struct { int dummy; } spinlock_t;
typedef enum { IRQ_NONE, IRQ_HANDLED } irqreturn_t;
typedef irqreturn_t (*irq_handler_t) (int irq, void *data);
struct device { int numa_node; };
struct page;
struct pci_dev;

#define __iomem
#define __force
#define EXPORT_SYMBOL(x)
#define EXPORT_SYMBOL_GPL(x)
#define GFP_KERNEL 0u
#define GFP_ATOMIC 1u
#define NUMA_NO_NODE (-1)
#define PAGE_SHIFT 12
#define PAGE_SIZE (1UL << PAGE_SHIFT)

#define likely(x)   __builtin_expect(!!(x), 1)
#define unlikely(x) __builtin_expect(!!(x), 0)
#define dma_rmb() __asm__ __volatile__("" ::: "memory")
#define dma_wmb() __asm__ __volatile__("" ::: "memory")
#define min_t(t, a, b) ({ t _a = (a); t _b = (b); _a < _b ? _a : _b; })
#define ilog2(n) ((n) ? 63 - __builtin_clzll ((unsigned long long)(n)) : -1)

#define cpu_to_be16(x) ((u16)__builtin_bswap16 ((u16)(x)))
#define cpu_to_be32(x) ((u32)__builtin_bswap32 ((u32)(x)))
#define cpu_to_be64(x) ((u64)__builtin_bswap64 ((u64)(x)))
#define be16_to_cpu(x) ((u16)__builtin_bswap16 ((u16)(x)))
#define be32_to_cpu(x) ((u32)__builtin_bswap32 ((u32)(x)))
#define be64_to_cpu(x) ((u64)__builtin_bswap64 ((u64)(x)))

#define dev_dbg(d, ...)  do { (void)(d); } while (0)
#define dev_err(d, ...)  do { (void)(d); } while (0)
#define dev_info(d, ...) do { (void)(d); } while (0)
#define spin_lock_init(l) do { (void)(l); } while (0)

/* ---- allocation, with failure injection ---- */
static long kshim_fail_alloc_after = -1;   /* -1: never fail */
static long kshim_live_allocs;
static inline bool kshim_alloc_ok (void)
{
  if (kshim_fail_alloc_after == 0)
    return false;
  if (kshim_fail_alloc_after > 0)
    kshim_fail_alloc_after--;
  return true;
}
static inline void *kshim_zalloc (size_t n)
{
  if (!kshim_alloc_ok ())
    return NULL;
  void *p = calloc (1, n ? n : 1);
  if (p)
    kshim_live_allocs++;
  return p;
}
static inline void kshim_free (const void *p)
{
  if (p) {
    kshim_live_allocs--;
    free ((void *)p);
  }
}
#define kzalloc_obj(v) kshim_zalloc (sizeof (v))
#define kzalloc(n, g) kshim_zalloc (n)
#define kmalloc(n, g) kshim_zalloc (n)
#define kvzalloc_node(n, g, node) kshim_zalloc (n)
#define kfree(p) kshim_free (p)
#define kvfree(p) kshim_free (p)

/* ---- DMA: identity mapped ---- */
static inline int dev_to_node (struct device *d) { return d ? d->numa_node : NUMA_NO_NODE; }
static inline void set_dev_node (struct device *d, int n) { if (d) d->numa_node = n; }
static inline void *dma_alloc_coherent (struct device *d, size_t n, dma_addr_t *h, gfp_t g)
{
  void *p = kshim_zalloc (n);
  (void)d; (void)g;
  *h = (dma_addr_t)(uintptr_t)p;
  return p;
}
static inline void dma_free_coherent (struct device *d, size_t n, void *p, dma_addr_t h)
{
  (void)d; (void)n;
  if (p && h != (dma_addr_t)(uintptr_t)p)
    abort ();                                  /* freeing with the wrong handle */
  kshim_free (p);
}
enum dma_data_direction { DMA_BIDIRECTIONAL, DMA_TO_DEVICE, DMA_FROM_DEVICE };
#define dma_map_page(d, pg, off, sz, dir) ((dma_addr_t)(uintptr_t)(pg) + (off))
#define dma_unmap_page(d, a, sz, dir) do { (void)(d); (void)(a); } while (0)
#define dma_mapping_error(d, a) ((void)(d), (void)(a), 0)
#define dma_sync_single_for_cpu(d, a, sz, dir) do { (void)(d); (void)(a); } while (0)
#define dma_sync_single_for_device(d, a, sz, dir) do { (void)(d); (void)(a); } while (0)

static inline struct page *alloc_pages_node (int node, gfp_t g, unsigned order)
{
  (void)node; (void)g; (void)order;
  if (!kshim_alloc_ok ())
    return NULL;
  void *p = aligned_alloc (PAGE_SIZE, PAGE_SIZE);
  if (p) {
    memset (p, 0, PAGE_SIZE);
    kshim_live_allocs++;
  }
  return (struct page *)p;
}
#define put_page(pg) kshim_free (pg)
#define page_address(pg) ((void *)(pg))

/* ---- MMIO: doorbells are plain memory ---- */
/* Optional device model: called after every write, may rewrite memory. */
static void (*kshim_write_hook) (volatile void *addr, u64 val, int width);
static inline void writel (u32 v, volatile void *a)
{
  *(volatile u32 *)a = v;
  if (kshim_write_hook)
    kshim_write_hook (a, v, 4);
}
static inline void writeq (u64 v, volatile void *a)
{
  *(volatile u64 *)a = v;
  if (kshim_write_hook)
    kshim_write_hook (a, v, 8);
}
static inline u64 readq (const volatile void *a) { return *(const volatile u64 *)a; }
static inline u32 readl (const volatile void *a) { return *(const volatile u32 *)a; }

/* ---- IRQ / PCI: never reached by the tests ---- */
#define to_pci_dev(d) ((struct pci_dev *)(void *)(d))
#define pci_irq_vector(pdev, v) ((void)(pdev), (int)(v))
static int kshim_request_irq_rc;             /* 0: request_irq succeeds */
#define request_irq(irq, h, fl, name, data) ((void)(irq), (void)(h), (void)(data), kshim_request_irq_rc)
#define free_irq(irq, data) do { (void)(irq); (void)(data); } while (0)

#endif /* KSHIM_H */
