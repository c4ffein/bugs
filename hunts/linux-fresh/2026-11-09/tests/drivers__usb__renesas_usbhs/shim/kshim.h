/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Minimal userspace stand-ins for the kernel APIs that
** drivers/usb/renesas_usbhs/{pipe,fifo}.c use.  Every shim/linux/*.h
** includes this one file, so nothing from the real kernel include tree
** (or tools/include) is ever pulled in. */
#ifndef USBHS_KSHIM_H
#define USBHS_KSHIM_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>

#include "hegel_c.h"

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t  s32;
typedef uint64_t dma_addr_t;
typedef uint32_t gfp_t;

#define __iomem
#define __maybe_unused __attribute__((unused))
#define fallthrough __attribute__((__fallthrough__))
#define likely(x)   __builtin_expect(!!(x), 1)
#define unlikely(x) __builtin_expect(!!(x), 0)

#ifndef ENOTSUPP
#define ENOTSUPP 524
#endif

#define container_of(ptr, type, member) \
  ((type *)((char *)(ptr) - offsetof(type, member)))

#define min(a, b) ({ __typeof__(a) _a = (a); __typeof__(b) _b = (b); _a < _b ? _a : _b; })
#define max(a, b) ({ __typeof__(a) _a = (a); __typeof__(b) _b = (b); _a > _b ? _a : _b; })
#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))
#define BIT(n) (1UL << (n))

/* ---- error pointers ---- */
#define MAX_ERRNO 4095
static inline void *ERR_PTR (long e) { return (void *)e; }
static inline long PTR_ERR (const void *p) { return (long)p; }
static inline bool IS_ERR (const void *p)
{
  return (unsigned long)p >= (unsigned long)-MAX_ERRNO;
}

/* ---- WARN / BUG: reached by valid input = a finding ---- */
#define WARN_ON(c) ({ int _w = !!(c); if (_w) hegel_fail ("WARN_ON hit: " #c); _w; })
#define BUG_ON(c)  do { if (c) { hegel_fail ("BUG_ON hit: " #c); } } while (0)

/* ---- logging: dev_err is counted so tests can assert a clean path ---- */
extern int kshim_dev_err_count;
#define dev_err(dev, ...) do { (void)(dev); kshim_dev_err_count++; } while (0)
#define dev_dbg(dev, ...) do { (void)(dev); if (0) fprintf (stderr, __VA_ARGS__); } while (0)
#define dev_info(dev, ...) do { (void)(dev); } while (0)

/* ---- allocation ---- */
#define GFP_KERNEL 0
#define GFP_ATOMIC 0
#define kfree(p) free (p)
#define kzalloc(sz, gfp) calloc (1, (sz))
#define kzalloc_objs(P, COUNT, ...) ((__typeof__(P) *)calloc ((COUNT), sizeof (__typeof__(P))))

/* ---- delay ---- */
#define udelay(x) do { (void)(x); } while (0)
#define mdelay(x) do { (void)(x); } while (0)

/* ---- locks ---- */
typedef int spinlock_t;
#define spin_lock_init(l) do { *(l) = 0; } while (0)
#define spin_lock_irqsave(l, f) do { (void)(l); (f) = 0; } while (0)
#define spin_unlock_irqrestore(l, f) do { (void)(l); (void)(f); } while (0)

/* ---- lists ---- */
struct list_head { struct list_head *next, *prev; };
static inline void INIT_LIST_HEAD (struct list_head *l) { l->next = l; l->prev = l; }
static inline void __list_add (struct list_head *n, struct list_head *prev,
                               struct list_head *next)
{
  next->prev = n; n->next = next; n->prev = prev; prev->next = n;
}
static inline void list_add_tail (struct list_head *n, struct list_head *h)
{
  __list_add (n, h->prev, h);
}
static inline void __list_del (struct list_head *prev, struct list_head *next)
{
  next->prev = prev; prev->next = next;
}
static inline void list_del_init (struct list_head *e)
{
  __list_del (e->prev, e->next); INIT_LIST_HEAD (e);
}
static inline void list_move_tail (struct list_head *e, struct list_head *h)
{
  __list_del (e->prev, e->next); list_add_tail (e, h);
}
static inline int list_empty (const struct list_head *h) { return h->next == h; }
#define list_entry(ptr, type, member) container_of (ptr, type, member)
#define list_first_entry_or_null(head, type, member) \
  (list_empty (head) ? NULL : list_entry ((head)->next, type, member))

/* ---- devices ---- */
struct device { void *of_node; };
struct platform_device { struct device dev; };
#define dev_of_node(d) ((d)->of_node)
struct clk;
struct extcon_dev;
struct reset_control;
struct phy;
struct notifier_block;

/* ---- work ---- */
struct work_struct;
typedef void (*work_func_t) (struct work_struct *);
struct work_struct { work_func_t func; };
struct delayed_work { struct work_struct work; };
extern struct work_struct *kshim_last_work;
#define INIT_WORK(w, f) do { (w)->func = (f); } while (0)
static inline bool schedule_work (struct work_struct *w) { kshim_last_work = w; return true; }

/* ---- dmaengine: no channel is ever available in these tests ---- */
typedef int dma_cookie_t;
enum dma_transfer_direction { DMA_MEM_TO_MEM, DMA_MEM_TO_DEV, DMA_DEV_TO_MEM };
enum dma_transaction_type { DMA_MEMCPY, DMA_SLAVE };
#define DMA_PREP_INTERRUPT 1UL
#define DMA_CTRL_ACK       2UL
typedef struct { unsigned long bits; } dma_cap_mask_t;
#define dma_cap_zero(m)   ((m).bits = 0)
#define dma_cap_set(t, m) ((m).bits |= 1UL << (t))
struct dma_device { struct device *dev; };
struct dma_chan { struct dma_device *device; void *private; };
struct dmaengine_result { int result; u32 residue; };
struct dma_async_tx_descriptor {
  void (*callback_result) (void *, const struct dmaengine_result *);
  void *callback_param;
};
typedef bool (*dma_filter_fn) (struct dma_chan *, void *);
static inline struct dma_chan *dma_request_channel (dma_cap_mask_t m, dma_filter_fn fn, void *p)
{
  (void)m; (void)fn; (void)p; return NULL;
}
static inline struct dma_chan *dma_request_chan (struct device *d, const char *n)
{
  (void)d; (void)n; return ERR_PTR (-ENODEV);
}
static inline void dma_release_channel (struct dma_chan *c) { (void)c; }
static inline int dmaengine_terminate_sync (struct dma_chan *c) { (void)c; return 0; }
static inline struct dma_async_tx_descriptor *
dmaengine_prep_slave_single (struct dma_chan *c, dma_addr_t a, size_t l,
                             enum dma_transfer_direction d, unsigned long f)
{
  (void)c; (void)a; (void)l; (void)d; (void)f; return NULL;
}
static inline dma_cookie_t dmaengine_submit (struct dma_async_tx_descriptor *d) { (void)d; return 0; }
static inline void dma_async_issue_pending (struct dma_chan *c) { (void)c; }
struct shdma_slave { int slave_id; };
struct sh_dmae_slave { struct shdma_slave shdma_slave; };

/* ---- MMIO: implemented by the test's register model ---- */
void iowrite32_rep (void __iomem *addr, const void *buf, unsigned long count);
void ioread32_rep (void __iomem *addr, void *buf, unsigned long count);
void iowrite8 (u8 v, void __iomem *addr);
u32  ioread32 (void __iomem *addr);

#endif
