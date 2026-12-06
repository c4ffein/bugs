/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Minimal userspace stand-ins for the kernel APIs the s5p-mfc files touch.
** Every shim header under shim/linux, shim/media, shim/asm includes this
** one.  Only what s5p_mfc_opr.c / s5p_mfc_opr_v6.c and the headers they pull
** in actually use is here; types the driver only embeds or points at are
** empty-ish structs. */
#ifndef MFC_KSHIM_H
#define MFC_KSHIM_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <limits.h>
#include <linux/types.h>          /* system uapi: __u8 .. __u64, __s32 */

#include "hegel_c.h"

/* ---- annotations ---- */
#ifndef __user
#define __user
#endif
#define __iomem
#define __force
#define __always_unused
#define __maybe_unused
#ifndef __packed
#define __packed __attribute__ ((packed))
#endif

/* ---- integer types ---- */
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;
/* Exynos SoCs are 32-bit DMA masters: model dma_addr_t as u32. */
typedef u32 dma_addr_t;
typedef unsigned int gfp_t;
#define GFP_KERNEL 0u

/* ---- arithmetic helpers (same definitions as include/linux) ---- */
#define ALIGN(x, a) \
  (((x) + ((__typeof__ (x)) (a) - 1)) & ~((__typeof__ (x)) (a) - 1))
#define __ALIGN_MASK(x, mask) (((x) + (mask)) & ~(mask))
#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#define BIT(nr) (1UL << (nr))
#define BITS_PER_LONG ((int) (8 * sizeof (unsigned long)))
#define container_of(ptr, type, member) \
  ((type *) ((char *) (ptr) - offsetof (type, member)))
#define IS_ENABLED(x) 0

#define SZ_1K   0x00000400
#define SZ_2K   0x00000800
#define SZ_4K   0x00001000
#define SZ_8K   0x00002000
#define SZ_64K  0x00010000
#define SZ_128K 0x00020000
#define SZ_512K 0x00080000
#define SZ_1M   0x00100000
#define SZ_4M   0x00400000
#define SZ_8M   0x00800000

#define PAGE_SHIFT 12
#define PAGE_SIZE  (1UL << PAGE_SHIFT)

/* ---- printing: swallowed ---- */
#define KERN_ERR   ""
#define KERN_DEBUG ""
#define KERN_INFO  ""
#define KERN_WARNING ""
static inline int kshim_printk (const char * fmt, ...) { (void) fmt; return 0; }
#define printk kshim_printk
#define printk_ratelimited kshim_printk
#define pr_err kshim_printk
#define pr_info kshim_printk
#define pr_debug kshim_printk
#define pr_warn kshim_printk

/* ---- BUG / WARN: reached by valid input = a finding ---- */
#define BUG_ON(cond) \
  do { if (cond) hegel_fail ("BUG_ON(" #cond ") reached"); } while (0)
#define WARN_ON(cond) \
  ({ int __w = !!(cond); if (__w) hegel_fail ("WARN_ON(" #cond ") reached"); __w; })

/* ---- barriers ---- */
#define wmb() __sync_synchronize ()
#define rmb() __sync_synchronize ()
#define mb()  __sync_synchronize ()

/* ---- MMIO: the harness owns a fake register window ----
** kshim_reg_ok returns 0 for an address outside the window; the access is
** then dropped (and counted by the harness) instead of dereferenced. */
int kshim_reg_ok (const volatile void * addr, int is_write);

static inline u32 readl (const volatile void * addr)
{
  if (!kshim_reg_ok (addr, 0))
    return 0;
  return *(const volatile u32 *) addr;
}

static inline void writel (u32 value, volatile void * addr)
{
  if (!kshim_reg_ok (addr, 1))
    return;
  *(volatile u32 *) addr = value;
}
#define __raw_writel writel
#define __raw_readl readl

/* ---- bit ops on unsigned long words ---- */
static inline int test_and_set_bit (long nr, volatile unsigned long * addr)
{
  unsigned long m = 1UL << (nr % BITS_PER_LONG);
  volatile unsigned long * p = addr + nr / BITS_PER_LONG;
  int old = (*p & m) != 0;
  *p |= m;
  return old;
}
static inline int test_and_clear_bit (long nr, volatile unsigned long * addr)
{
  unsigned long m = 1UL << (nr % BITS_PER_LONG);
  volatile unsigned long * p = addr + nr / BITS_PER_LONG;
  int old = (*p & m) != 0;
  *p &= ~m;
  return old;
}
static inline void set_bit (long nr, volatile unsigned long * addr)
{ (void) test_and_set_bit (nr, addr); }
static inline void clear_bit (long nr, volatile unsigned long * addr)
{ (void) test_and_clear_bit (nr, addr); }
static inline int test_bit (long nr, const volatile unsigned long * addr)
{ return (addr[nr / BITS_PER_LONG] >> (nr % BITS_PER_LONG)) & 1UL; }

/* bitmap helpers used by s5p_mfc_alloc_priv_buf (defined by the harness of
** the test that compiles s5p_mfc_opr.c) */
unsigned long bitmap_find_next_zero_area (unsigned long * map, unsigned long size,
                                          unsigned long start, unsigned int nr,
                                          unsigned long align_mask);
void bitmap_set   (unsigned long * map, unsigned int start, unsigned int nbits);
void bitmap_clear (unsigned long * map, unsigned int start, unsigned int nbits);

/* ---- lists ---- */
struct list_head { struct list_head * next, * prev; };
static inline void INIT_LIST_HEAD (struct list_head * l) { l->next = l; l->prev = l; }
static inline int list_empty (const struct list_head * h) { return h->next == h; }
static inline void list_add_tail (struct list_head * n, struct list_head * h)
{
  n->prev = h->prev; n->next = h; h->prev->next = n; h->prev = n;
}
static inline void list_del (struct list_head * e)
{
  e->prev->next = e->next; e->next->prev = e->prev; e->next = e->prev = e;
}
#define list_entry(ptr, type, member) container_of (ptr, type, member)

/* ---- types the driver embeds or points at ---- */
typedef struct { int dummy; } spinlock_t;
typedef struct { int counter; } atomic_t;
typedef struct { int dummy; } wait_queue_head_t;
struct mutex { int dummy; };
struct timer_list { int dummy; };
struct work_struct { int dummy; };
struct workqueue_struct;
struct device { int dummy; };
struct platform_device { struct device dev; };
struct clk;
struct video_device;
struct file;
struct firmware { size_t size; const u8 * data; };

struct v4l2_device { int dummy; };
struct v4l2_ctrl_handler { int dummy; };
struct v4l2_fh { int dummy; };
struct v4l2_ctrl;

#define VB2_MAX_PLANES 8
struct vb2_queue { unsigned int type; unsigned int streaming; void * drv_priv; };
struct vb2_plane { unsigned int bytesused; unsigned int length; dma_addr_t dma_addr; };
struct vb2_buffer {
  struct vb2_queue * vb2_queue;
  unsigned int index;
  unsigned int num_planes;
  struct vb2_plane planes[VB2_MAX_PLANES];
};
struct vb2_v4l2_buffer { struct vb2_buffer vb2_buf; u32 flags; u32 field; u32 sequence; };

static inline dma_addr_t vb2_dma_contig_plane_dma_addr (struct vb2_buffer * vb,
                                                        unsigned int plane_no)
{ return vb->planes[plane_no].dma_addr; }
static inline unsigned long vb2_plane_size (struct vb2_buffer * vb, unsigned int plane_no)
{ return vb->planes[plane_no].length; }

static inline struct v4l2_fh * file_to_v4l2_fh (struct file * filp)
{ (void) filp; return NULL; }

/* coherent DMA (defined by the harness of the test that compiles s5p_mfc_opr.c) */
void * dma_alloc_coherent (struct device * dev, size_t size, dma_addr_t * handle, gfp_t gfp);
void   dma_free_coherent  (struct device * dev, size_t size, void * cpu, dma_addr_t handle);

#endif /* MFC_KSHIM_H */
