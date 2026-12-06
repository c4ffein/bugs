/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Minimal userspace stand-ins for what arch/mips/jazz/jazzdma.c uses.
**
** - R4030 registers are a fake register file (jazz_regs[]) indexed by
**   offset from 0xE0000000; any access outside it bumps jazz_bad_reg.
** - __get_free_pages is malloc of exactly PAGE_SIZE << order bytes, so
**   ASan's redzone sits right after the 32 KB VDMA page table.
** - arch_sync_dma_for_{device,cpu} record their last arguments.
** - printk counts calls (vdma_free's "other's dma pages" message is the
**   only one reachable with vdma_debug == 0).
** Register addresses below are the values from asm/jazz.h. */
#ifndef JAZZ_SHIM_H
#define JAZZ_SHIM_H

#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t dma_addr_t;
typedef uint64_t phys_addr_t;
typedef unsigned int gfp_t;

#define __init
#define asmlinkage
#define EXPORT_SYMBOL(x)
#define arch_initcall(fn) \
  static int (*const jazz_shim_initcall_##fn) (void) __attribute__ ((unused)) = fn
#define likely(x)   __builtin_expect (!!(x), 1)
#define unlikely(x) __builtin_expect (!!(x), 0)
#define BUG_ON(c)   do { if (c) abort (); } while (0)

/* ---- printk ---- */
#define KERN_INFO ""
static int jazz_printk_count;
static inline int jazz_printk (const char * fmt, ...)
{
  (void) fmt;
  jazz_printk_count++;
  return 0;
}
#define printk jazz_printk

/* ---- locks ---- */
typedef int spinlock_t;
#define DEFINE_SPINLOCK(x) spinlock_t x = 0
#define spin_lock_irqsave(l, f)      do { (void) (l); (f) = 0; } while (0)
#define spin_unlock_irqrestore(l, f) do { (void) (l); (void) (f); } while (0)

/* ---- memory ---- */
#define GFP_KERNEL   0x1u
#define GFP_DMA      0x2u
#define __GFP_NOWARN 0x4u
#define PAGE_SHIFT 12
#define PAGE_SIZE  (1UL << PAGE_SHIFT)
#define PAGE_ALIGN(x) (((x) + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1))

static inline int get_order (unsigned long size)
{
  int order = 0;
  size = (size - 1) >> PAGE_SHIFT;
  while (size) {
    order++;
    size >>= 1;
  }
  return order;
}

static inline unsigned long __get_free_pages (gfp_t gfp, unsigned int order)
{
  (void) gfp;
  void * p = malloc ((size_t) PAGE_SIZE << order);
  if (p)
    memset (p, 0xa5, (size_t) PAGE_SIZE << order);
  return (unsigned long) p;
}

struct page { int unused; };
static inline struct page * alloc_pages (gfp_t gfp, int order)
{
  (void) gfp; (void) order;
  return NULL;  /* jazz_dma_alloc is not exercised */
}
#define page_address(p)   ((void *) (p))
#define virt_to_page(v)   ((struct page *) (v))
#define virt_to_phys(v)   ((unsigned long) (v))
#define __pa(v)           ((unsigned long) (v))
#define __free_pages(p, o) do { (void) (p); (void) (o); } while (0)
#define UNCAC_BASE        0UL
#define CKSEG1ADDR(a)     ((unsigned long) (a))
#define CPHYSADDR(a)      ((unsigned long) (a))
#define dma_cache_wback_inv(a, s) do { (void) (a); (void) (s); } while (0)

/* ---- DMA API ---- */
#define DMA_MAPPING_ERROR (~(dma_addr_t) 0)
#define DMA_ATTR_SKIP_CPU_SYNC (1UL << 5)
#define DMA_ATTR_NO_WARN       (1UL << 8)
#define DMA_ATTR_MMIO          (1UL << 10)

enum dma_data_direction {
  DMA_BIDIRECTIONAL = 0,
  DMA_TO_DEVICE = 1,
  DMA_FROM_DEVICE = 2,
  DMA_NONE = 3,
};

struct device { int unused; };

struct scatterlist {
  phys_addr_t  phys;
  unsigned int length;
  dma_addr_t   dma_address;
  unsigned int dma_length;
};
#define sg_phys(sg)    ((sg)->phys)
#define sg_dma_len(sg) ((sg)->dma_length)
#define for_each_sg(sglist, sg, nr, __i) \
  for ((__i) = 0, (sg) = (sglist); (__i) < (nr); (__i)++, (sg)++)

struct dma_map_ops {
  void * (*alloc) (struct device *, size_t, dma_addr_t *, gfp_t, unsigned long);
  void (*free) (struct device *, size_t, void *, dma_addr_t, unsigned long);
  dma_addr_t (*map_phys) (struct device *, phys_addr_t, size_t,
                          enum dma_data_direction, unsigned long);
  void (*unmap_phys) (struct device *, dma_addr_t, size_t,
                      enum dma_data_direction, unsigned long);
  int (*map_sg) (struct device *, struct scatterlist *, int,
                 enum dma_data_direction, unsigned long);
  void (*unmap_sg) (struct device *, struct scatterlist *, int,
                    enum dma_data_direction, unsigned long);
  void (*sync_single_for_cpu) (struct device *, dma_addr_t, size_t,
                               enum dma_data_direction);
  void (*sync_single_for_device) (struct device *, dma_addr_t, size_t,
                                  enum dma_data_direction);
  void (*sync_sg_for_cpu) (struct device *, struct scatterlist *, int,
                           enum dma_data_direction);
  void (*sync_sg_for_device) (struct device *, struct scatterlist *, int,
                              enum dma_data_direction);
  void * mmap;
  void * get_sgtable;
  void * alloc_pages_op;
  void * free_pages;
};
#define dma_common_mmap        ((void *) 0)
#define dma_common_get_sgtable ((void *) 0)
#define dma_common_alloc_pages ((void *) 0)
#define dma_common_free_pages  ((void *) 0)

/* Cache maintenance: record what the DMA ops asked for. */
static phys_addr_t jazz_sync_last_phys;
static size_t      jazz_sync_last_size;
static int         jazz_sync_calls;
static inline void arch_sync_dma_for_device (phys_addr_t p, size_t s,
                                             enum dma_data_direction d)
{
  (void) d;
  jazz_sync_last_phys = p;
  jazz_sync_last_size = s;
  jazz_sync_calls++;
}
static inline void arch_sync_dma_for_cpu (phys_addr_t p, size_t s,
                                          enum dma_data_direction d)
{
  (void) d;
  jazz_sync_last_phys = p;
  jazz_sync_last_size = s;
  jazz_sync_calls++;
}
#define arch_dma_prep_coherent(p, s) do { (void) (p); (void) (s); } while (0)

/* ---- asm/dma.h ---- */
#define DMA_MODE_READ  0x44
#define DMA_MODE_WRITE 0x48

/* ---- asm/jazz.h: R4030 registers as a fake register file ---- */
#define JAZZ_REG_BASE 0xE0000000UL
#define JAZZ_REG_SPAN 0x400UL
static unsigned int jazz_regs[JAZZ_REG_SPAN / 4];
static unsigned int jazz_reg_sink;
static int jazz_bad_reg;
static unsigned int jazz_dummy_device;

#define JAZZ_DUMMY_DEVICE       ((unsigned long) &jazz_dummy_device)
#define JAZZ_SCSI_DMA   0
#define JAZZ_FLOPPY_DMA 1
#define JAZZ_AUDIOL_DMA 2
#define JAZZ_AUDIOR_DMA 3
#define JAZZ_R4030_CONFIG       0xE0000000UL
#define JAZZ_R4030_INV_ADDR     0xE0000010UL
#define JAZZ_R4030_TRSTBL_BASE  0xE0000018UL
#define JAZZ_R4030_TRSTBL_LIM   0xE0000020UL
#define JAZZ_R4030_TRSTBL_INV   0xE0000028UL
#define JAZZ_R4030_R_FAIL_ADDR  0xE0000038UL
#define JAZZ_R4030_M_FAIL_ADDR  0xE0000040UL
#define JAZZ_R4030_IRQ_SOURCE   0xE0000200UL
#define JAZZ_R4030_I386_ERROR   0xE0000208UL

static inline unsigned int * jazz_reg_slot (unsigned long addr)
{
  if (addr >= JAZZ_REG_BASE && addr < JAZZ_REG_BASE + JAZZ_REG_SPAN && (addr & 3) == 0)
    return &jazz_regs[(addr - JAZZ_REG_BASE) / 4];
  jazz_bad_reg++;
  return &jazz_reg_sink;
}
static inline unsigned int r4030_read_reg32 (unsigned long addr)
{
  return *jazz_reg_slot (addr);
}
static inline void r4030_write_reg32 (unsigned long addr, unsigned val)
{
  *jazz_reg_slot (addr) = val;
}

#endif /* JAZZ_SHIM_H */
