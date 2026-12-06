/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* One userspace stand-in for every <linux/...> header that
** drivers/dma/amd/ptdma/{ptdma-dev.c,ptdma-dmaengine.c,ptdma.h},
** drivers/dma/amd/ae4dma/ae4dma.h, drivers/dma/virt-dma.{c,h} and
** drivers/dma/dmaengine.h use.  Each shim/linux/<name>.h includes only this.
**
** Written from scratch with only the fields and helpers the driver touches;
** behaviour that matters to the tests (MMIO, allocators, IRQ registration)
** goes through shim_* functions defined in ptdma_harness.h. */
#ifndef PTDMA_SHIM_H
#define PTDMA_SHIM_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <errno.h>

/* ---- types ---- */
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;
typedef u32 __le32;
typedef u64 dma_addr_t;
typedef unsigned int gfp_t;
typedef struct { long counter; } atomic_t;
typedef struct { long long counter; } atomic64_t;

#define GFP_KERNEL 0x1u
#define GFP_NOWAIT 0x2u
#define GFP_ATOMIC 0x4u

/* ---- compiler / kernel.h ---- */
#define __iomem
#define __force
#define __must_check
#define ____cacheline_aligned __attribute__ ((aligned (64)))
#define likely(x)   __builtin_expect (!!(x), 1)
#define unlikely(x) __builtin_expect (!!(x), 0)
#define barrier() __asm__ __volatile__ ("" : : : "memory")
#define wmb() __sync_synchronize ()
#define rmb() __sync_synchronize ()
#define mb()  __sync_synchronize ()

#ifndef container_of
#define container_of(ptr, type, member) ((type *)((char *)(ptr) - offsetof (type, member)))
#endif
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#define lower_32_bits(n) ((u32)((n) & 0xffffffffu))
#define upper_32_bits(n) ((u32)(((u64)(n) >> 16) >> 16))
#define BIT(nr) (1UL << (nr))
#define GENMASK(h, l) (((~0UL) << (l)) & (~0UL >> (63 - (h))))

/* ---- bitfield.h ---- */
#define FIELD_GET(mask, reg) \
  ((__typeof__ (mask))(((reg) & (mask)) >> __builtin_ctzll (mask)))
#define FIELD_PREP(mask, val) \
  ((__typeof__ (mask))(((__typeof__ (mask))(val) << __builtin_ctzll (mask)) & (mask)))

/* ---- bug.h: a BUG/WARN reached by valid use is a test failure ---- */
void shim_bug (const char *file, int line, const char *what) __attribute__ ((noreturn));
void shim_warn (const char *file, int line, const char *what);
#define BUG() shim_bug (__FILE__, __LINE__, "BUG()")
#define BUG_ON(c) do { if (c) shim_bug (__FILE__, __LINE__, "BUG_ON(" #c ")"); } while (0)
#define WARN_ON(c) ({ int __w = !!(c); if (__w) shim_warn (__FILE__, __LINE__, "WARN_ON(" #c ")"); __w; })
#define WARN_ON_ONCE(c) WARN_ON (c)
#define lockdep_assert_held(l) do { (void)(l); } while (0)

/* ---- module.h / export.h ---- */
#define EXPORT_SYMBOL(s)
#define EXPORT_SYMBOL_GPL(s)
#define MODULE_AUTHOR(s)
#define MODULE_DESCRIPTION(s)
#define MODULE_LICENSE(s)
#define MODULE_VERSION(s)

/* ---- list.h (own minimal implementation) ---- */
struct list_head {
  struct list_head *next, *prev;
};
#define SHIM_LIST_POISON1 ((struct list_head *)0x100)
#define SHIM_LIST_POISON2 ((struct list_head *)0x122)
#define LIST_HEAD_INIT(name) { &(name), &(name) }
#define LIST_HEAD(name) struct list_head name = LIST_HEAD_INIT (name)
static inline void INIT_LIST_HEAD (struct list_head *l) { l->next = l; l->prev = l; }
static inline void shim_list_insert (struct list_head *n, struct list_head *prev,
                                     struct list_head *next)
{
  next->prev = n;
  n->next = next;
  n->prev = prev;
  prev->next = n;
}
static inline void list_add (struct list_head *n, struct list_head *h)
{
  shim_list_insert (n, h, h->next);
}
static inline void list_add_tail (struct list_head *n, struct list_head *h)
{
  shim_list_insert (n, h->prev, h);
}
static inline void shim_list_unlink (struct list_head *e)
{
  e->next->prev = e->prev;
  e->prev->next = e->next;
}
static inline void list_del (struct list_head *e)
{
  shim_list_unlink (e);
  e->next = SHIM_LIST_POISON1;
  e->prev = SHIM_LIST_POISON2;
}
static inline void list_del_init (struct list_head *e)
{
  shim_list_unlink (e);
  INIT_LIST_HEAD (e);
}
static inline void list_move_tail (struct list_head *e, struct list_head *h)
{
  shim_list_unlink (e);
  list_add_tail (e, h);
}
static inline int list_empty (const struct list_head *h) { return h->next == h; }
static inline void list_splice_tail_init (struct list_head *list, struct list_head *head)
{
  if (!list_empty (list)) {
    struct list_head *first = list->next, *last = list->prev, *at = head->prev;
    first->prev = at;
    at->next = first;
    last->next = head;
    head->prev = last;
    INIT_LIST_HEAD (list);
  }
}
#define list_entry(ptr, type, member) container_of (ptr, type, member)
#define list_first_entry(ptr, type, member) list_entry ((ptr)->next, type, member)
#define list_first_entry_or_null(ptr, type, member) \
  (!list_empty (ptr) ? list_first_entry (ptr, type, member) : NULL)
#define list_next_entry(pos, member) list_entry ((pos)->member.next, __typeof__ (*(pos)), member)
#define list_for_each_entry(pos, head, member) \
  for (pos = list_first_entry (head, __typeof__ (*pos), member); &pos->member != (head); \
       pos = list_next_entry (pos, member))
#define list_for_each_entry_safe(pos, n, head, member) \
  for (pos = list_first_entry (head, __typeof__ (*pos), member), \
       n = list_next_entry (pos, member); \
       &pos->member != (head); pos = n, n = list_next_entry (n, member))

/* ---- spinlock.h / mutex.h / wait.h / completion (single-threaded) ---- */
typedef struct { int locked; } spinlock_t;
#define spin_lock_init(l) do { (l)->locked = 0; } while (0)
#define spin_lock(l) do { (void)(l); } while (0)
#define spin_unlock(l) do { (void)(l); } while (0)
#define spin_lock_irq(l) do { (void)(l); } while (0)
#define spin_unlock_irq(l) do { (void)(l); } while (0)
#define spin_lock_irqsave(l, f) do { (void)(l); (f) = 0; } while (0)
#define spin_unlock_irqrestore(l, f) do { (void)(l); (void)(f); } while (0)
struct mutex { int locked; };
#define mutex_init(m) do { (m)->locked = 0; } while (0)
#define mutex_lock(m) do { (void)(m); } while (0)
#define mutex_unlock(m) do { (void)(m); } while (0)
typedef struct { int dummy; } wait_queue_head_t;
#define init_waitqueue_head(w) do { (void)(w); } while (0)
#define wake_up(w) do { (void)(w); } while (0)
struct completion { unsigned int done; };
#define init_completion(c) do { (c)->done = 0; } while (0)
#define reinit_completion(c) do { (c)->done = 0; } while (0)
#define complete(c) do { (c)->done++; } while (0)
static inline unsigned long wait_for_completion_timeout (struct completion *c, unsigned long t)
{
  (void)t;
  return c->done ? 1 : 0;
}
#define msecs_to_jiffies(m) ((unsigned long)(m))

/* ---- workqueue / interrupt.h ---- */
struct work_struct { int dummy; };
struct delayed_work { struct work_struct work; };
struct workqueue_struct;
typedef enum { IRQ_NONE = 0, IRQ_HANDLED = 1, IRQ_WAKE_THREAD = 2 } irqreturn_t;
typedef irqreturn_t (*irq_handler_t) (int, void *);
int shim_request_irq (unsigned int irq, irq_handler_t h, unsigned long flags, const char *name,
                      void *dev);
void shim_free_irq (unsigned int irq, void *dev);
#define request_irq(i, h, f, n, d) shim_request_irq ((i), (h), (f), (n), (d))
#define free_irq(i, d) shim_free_irq ((i), (d))
struct tasklet_struct {
  void (*callback) (struct tasklet_struct *);
  int scheduled;
};
static inline void tasklet_setup (struct tasklet_struct *t, void (*cb) (struct tasklet_struct *))
{
  t->callback = cb;
  t->scheduled = 0;
}
#define tasklet_schedule(t) do { (t)->scheduled = 1; } while (0)
#define tasklet_kill(t) do { (t)->scheduled = 0; } while (0)
#define from_tasklet(var, t, field) container_of (t, __typeof__ (*var), field)

/* ---- device.h ---- */
struct device { const char *name; };
static inline const char *dev_name (const struct device *d) { return d ? d->name : "(null)"; }
void shim_dev_log (const char *level, const struct device *d, const char *fmt, ...)
  __attribute__ ((format (printf, 3, 4)));
#define dev_err(d, ...) shim_dev_log ("err", (d), __VA_ARGS__)
#define dev_warn(d, ...) shim_dev_log ("warn", (d), __VA_ARGS__)
#define dev_info(d, ...) shim_dev_log ("info", (d), __VA_ARGS__)
#define dev_dbg(d, ...) do { if (0) shim_dev_log ("dbg", (d), __VA_ARGS__); } while (0)
#define dev_vdbg(d, ...) do { if (0) shim_dev_log ("vdbg", (d), __VA_ARGS__); } while (0)
void *shim_devm_zalloc (struct device *d, size_t n);
char *shim_devm_kasprintf (struct device *d, gfp_t gfp, const char *fmt, ...)
  __attribute__ ((format (printf, 3, 4)));
#define devm_kzalloc(d, n, g) shim_devm_zalloc ((d), (n))
#define devm_kzalloc_obj(d, P, ...) ((__typeof__ (P) *)shim_devm_zalloc ((d), sizeof (P)))
#define devm_kzalloc_objs(d, P, n, ...) \
  ((__typeof__ (P) *)shim_devm_zalloc ((d), sizeof (P) * (size_t)(n)))
#define devm_kasprintf(d, g, ...) shim_devm_kasprintf ((d), (g), __VA_ARGS__)

/* ---- slab ---- */
struct kmem_cache {
  const char *name;
  size_t size;
  long live;
};
#define SLAB_HWCACHE_ALIGN 0x1u
struct kmem_cache *shim_kmem_cache_create (const char *name, size_t size);
void *shim_kmem_cache_zalloc (struct kmem_cache *c, gfp_t gfp);
void shim_kmem_cache_free (struct kmem_cache *c, void *p);
void shim_kmem_cache_destroy (struct kmem_cache *c);
#define kmem_cache_create(n, s, a, f, ctor) shim_kmem_cache_create ((n), (s))
#define kmem_cache_zalloc(c, g) shim_kmem_cache_zalloc ((c), (g))
#define kmem_cache_free(c, p) shim_kmem_cache_free ((c), (p))
#define kmem_cache_destroy(c) shim_kmem_cache_destroy (c)

/* ---- dmapool.h / dma-mapping.h ---- */
struct dma_pool { int dummy; };
struct dma_pool *shim_dma_pool_create (const char *name, struct device *d, size_t size,
                                       size_t align, size_t boundary);
void shim_dma_pool_destroy (struct dma_pool *p);
#define dma_pool_create(n, d, s, a, b) shim_dma_pool_create ((n), (d), (s), (a), (b))
#define dma_pool_destroy(p) shim_dma_pool_destroy (p)
void *shim_dma_alloc_coherent (struct device *d, size_t size, dma_addr_t *h, gfp_t gfp);
void shim_dma_free_coherent (struct device *d, size_t size, void *cpu, dma_addr_t h);
#define dma_alloc_coherent(d, s, h, g) shim_dma_alloc_coherent ((d), (s), (h), (g))
#define dma_free_coherent(d, s, c, h) shim_dma_free_coherent ((d), (s), (c), (h))
#define DMA_BIT_MASK(n) (((n) == 64) ? ~0ULL : ((1ULL << (n)) - 1))

/* ---- pci.h ---- */
struct msix_entry { u32 vector; u16 entry; };
struct pci_dev { struct device dev; unsigned int irq; };

/* ---- io ---- */
void shim_iowrite32 (u32 v, void *addr);
u32 shim_ioread32 (void *addr);
#define iowrite32(v, a) shim_iowrite32 ((u32)(v), (void *)(a))
#define ioread32(a) shim_ioread32 ((void *)(a))
#define writel(v, a) shim_iowrite32 ((u32)(v), (void *)(a))
#define readl(a) shim_ioread32 ((void *)(a))

/* ---- debugfs ---- */
struct dentry;

/* ---- dmaengine.h (the public one; drivers/dma/dmaengine.h is used as is) ---- */
typedef s32 dma_cookie_t;
#define DMA_MIN_COOKIE 1

enum dma_status {
  DMA_COMPLETE,
  DMA_IN_PROGRESS,
  DMA_PAUSED,
  DMA_ERROR,
  DMA_OUT_OF_ORDER,
};

enum dma_transaction_type {
  DMA_MEMCPY,
  DMA_XOR,
  DMA_PQ,
  DMA_XOR_VAL,
  DMA_PQ_VAL,
  DMA_MEMSET,
  DMA_MEMSET_SG,
  DMA_INTERRUPT,
  DMA_PRIVATE,
  DMA_ASYNC_TX,
  DMA_SLAVE,
  DMA_CYCLIC,
  DMA_INTERLEAVE,
  DMA_COMPLETION_NO_ORDER,
  DMA_REPEAT,
  DMA_LOAD_EOT,
  DMA_TX_TYPE_END,
};

enum dma_transfer_direction {
  DMA_MEM_TO_MEM,
  DMA_MEM_TO_DEV,
  DMA_DEV_TO_MEM,
  DMA_DEV_TO_DEV,
  DMA_TRANS_NONE,
};

enum dma_ctrl_flags {
  DMA_PREP_INTERRUPT = (1 << 0),
  DMA_CTRL_ACK = (1 << 1),
  DMA_PREP_PQ_DISABLE_P = (1 << 2),
  DMA_PREP_PQ_DISABLE_Q = (1 << 3),
  DMA_PREP_CONTINUE = (1 << 4),
  DMA_PREP_FENCE = (1 << 5),
  DMA_CTRL_REUSE = (1 << 6),
  DMA_PREP_CMD = (1 << 7),
  DMA_PREP_REPEAT = (1 << 8),
  DMA_PREP_LOAD_EOT = (1 << 9),
};

enum dma_slave_buswidth {
  DMA_SLAVE_BUSWIDTH_UNDEFINED = 0,
  DMA_SLAVE_BUSWIDTH_64_BYTES = 64,
};

enum dma_residue_granularity {
  DMA_RESIDUE_GRANULARITY_DESCRIPTOR = 0,
  DMA_RESIDUE_GRANULARITY_SEGMENT = 1,
  DMA_RESIDUE_GRANULARITY_BURST = 2,
};

enum dmaengine_tx_result {
  DMA_TRANS_NOERROR = 0,
  DMA_TRANS_READ_FAILED,
  DMA_TRANS_WRITE_FAILED,
  DMA_TRANS_ABORTED,
};

struct dmaengine_result {
  enum dmaengine_tx_result result;
  u32 residue;
};

typedef struct { unsigned long bits[1]; } dma_cap_mask_t;
#define dma_cap_set(tx, mask) ((mask).bits[0] |= 1UL << (tx))

typedef void (*dma_async_tx_callback) (void *dma_async_param);
typedef void (*dma_async_tx_callback_result) (void *dma_async_param,
                                              const struct dmaengine_result *result);

struct dma_chan;
struct dmaengine_unmap_data;

struct dma_async_tx_descriptor {
  dma_cookie_t cookie;
  unsigned long flags;
  dma_addr_t phys;
  struct dma_chan *chan;
  dma_cookie_t (*tx_submit) (struct dma_async_tx_descriptor *tx);
  int (*desc_free) (struct dma_async_tx_descriptor *tx);
  dma_async_tx_callback callback;
  dma_async_tx_callback_result callback_result;
  void *callback_param;
  struct dmaengine_unmap_data *unmap;
};

struct dma_tx_state {
  dma_cookie_t last;
  dma_cookie_t used;
  u32 residue;
  u32 in_flight_bytes;
};

struct dma_device;

struct dma_chan {
  struct dma_device *device;
  struct device *slave;
  dma_cookie_t cookie;
  dma_cookie_t completed_cookie;
  int chan_id;
  int client_count;
  struct list_head device_node;
  void *private;
};

struct dma_device {
  struct device *dev;
  struct list_head channels;
  dma_cap_mask_t cap_mask;
  u32 src_addr_widths;
  u32 dst_addr_widths;
  u32 directions;
  enum dma_residue_granularity residue_granularity;
  void (*device_free_chan_resources) (struct dma_chan *chan);
  struct dma_async_tx_descriptor *(*device_prep_dma_memcpy) (struct dma_chan *chan,
                                                            dma_addr_t dst, dma_addr_t src,
                                                            size_t len, unsigned long flags);
  struct dma_async_tx_descriptor *(*device_prep_dma_interrupt) (struct dma_chan *chan,
                                                               unsigned long flags);
  void (*device_issue_pending) (struct dma_chan *chan);
  enum dma_status (*device_tx_status) (struct dma_chan *chan, dma_cookie_t cookie,
                                       struct dma_tx_state *txstate);
  int (*device_pause) (struct dma_chan *chan);
  int (*device_resume) (struct dma_chan *chan);
  int (*device_terminate_all) (struct dma_chan *chan);
  void (*device_synchronize) (struct dma_chan *chan);
};

static inline void dma_async_tx_descriptor_init (struct dma_async_tx_descriptor *tx,
                                                 struct dma_chan *chan)
{
  tx->chan = chan;
}

/* Same contract as the kernel's: a cookie is complete when it is not in
** (last_complete, last_used], taking wrap-around into account. */
static inline enum dma_status dma_async_is_complete (dma_cookie_t cookie,
                                                     dma_cookie_t last_complete,
                                                     dma_cookie_t last_used)
{
  if (last_complete <= last_used) {
    if (cookie <= last_complete || cookie > last_used)
      return DMA_COMPLETE;
  } else {
    if (cookie <= last_complete && cookie > last_used)
      return DMA_COMPLETE;
  }
  return DMA_IN_PROGRESS;
}

static inline bool dmaengine_desc_test_reuse (struct dma_async_tx_descriptor *tx)
{
  return (tx->flags & DMA_CTRL_REUSE) == DMA_CTRL_REUSE;
}

static inline void dmaengine_desc_clear_reuse (struct dma_async_tx_descriptor *tx)
{
  tx->flags &= ~(unsigned long)DMA_CTRL_REUSE;
}

static inline void dma_descriptor_unmap (struct dma_async_tx_descriptor *tx)
{
  tx->unmap = NULL;
}

static inline void dma_run_dependencies (struct dma_async_tx_descriptor *tx) { (void)tx; }

static inline struct device *dmaengine_chan_dev (struct dma_chan *chan)
{
  return chan->device->dev;
}

static inline const char *dma_chan_name (struct dma_chan *chan)
{
  (void)chan;
  return "dma0chan0";
}

int shim_dma_async_device_register (struct dma_device *d);
void shim_dma_async_device_unregister (struct dma_device *d);
#define dma_async_device_register(d) shim_dma_async_device_register (d)
#define dma_async_device_unregister(d) shim_dma_async_device_unregister (d)

#endif /* PTDMA_SHIM_H */
