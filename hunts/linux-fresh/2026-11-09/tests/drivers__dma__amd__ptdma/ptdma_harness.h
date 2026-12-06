/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for drivers/dma/amd/ptdma: compiles ptdma-dev.c, ptdma-dmaengine.c
** and drivers/dma/virt-dma.c straight from the checkout into the test, and
** defines the shim functions declared in shim/ptdma_shim.h:
**   - an MMIO register file with a mock PT command queue: writing the tail
**     register hands the new descriptors to the "hardware" FIFO;
**     hw_complete() finishes the oldest one (status register, optional error
**     code) and raises the IRQ if queue interrupts are enabled
**   - counted allocators (devm, kmem_cache, dma_pool, coherent) with
**     failure injection
**   - BUG/WARN as test failures, dev_err/dev_info captured as text
**   - a client model (struct cdesc) recording callbacks and hardware state
**     for every descriptor a test prepares. */
#ifndef PTDMA_HARNESS_H
#define PTDMA_HARNESS_H

#include "hegel_c.h"
#include <stdarg.h>

#include "ptdma-dev.c"
#include "ptdma-dmaengine.c"
#include "virt-dma.c"

/* ---- failures ---- */

void shim_bug (const char *file, int line, const char *what)
{
  static char origin[512];
  snprintf (origin, sizeof (origin), "BUG at %s:%d", file, line);
  hegel_fail_with_origin (origin, what);
  abort ();
}

void shim_warn (const char *file, int line, const char *what)
{
  static char origin[512];
  snprintf (origin, sizeof (origin), "WARN at %s:%d", file, line);
  hegel_fail_with_origin (origin, what);
}

/* ---- logging ---- */

static char shim_last_log[512];
static char shim_last_level[8];
static int shim_log_count;

void shim_dev_log (const char *level, const struct device *d, const char *fmt, ...)
{
  va_list ap;
  (void)d;
  va_start (ap, fmt);
  vsnprintf (shim_last_log, sizeof (shim_last_log), fmt, ap);
  va_end (ap);
  snprintf (shim_last_level, sizeof (shim_last_level), "%s", level);
  shim_log_count++;
}

/* ---- allocators ---- */

static int shim_fail_devm;     /* devm allocations to let succeed before failing; -1 never */
static int shim_fail_kmem_create;
static int shim_fail_kmem_alloc;
static int shim_fail_pool;
static int shim_fail_coherent;
static int shim_fail_irq;
static int shim_fail_register;
static long shim_devm_live;
static long shim_pool_live;
static long shim_coherent_live;
static long shim_cache_live;   /* kmem caches not destroyed */
static int shim_irq_live;
static int shim_registered;

static bool shim_take_failure (int *ctr)
{
  if (*ctr < 0)
    return false;
  if (*ctr == 0) {
    *ctr = -1;
    return true;
  }
  (*ctr)--;
  return false;
}

void *shim_devm_zalloc (struct device *d, size_t n)
{
  (void)d;
  if (shim_take_failure (&shim_fail_devm))
    return NULL;
  void *p = calloc (1, n ? n : 1);
  if (p)
    shim_devm_live++; /* devm memory lives until the device goes; never freed here */
  return p;
}

char *shim_devm_kasprintf (struct device *d, gfp_t gfp, const char *fmt, ...)
{
  char buf[256];
  va_list ap;
  (void)gfp;
  va_start (ap, fmt);
  vsnprintf (buf, sizeof (buf), fmt, ap);
  va_end (ap);
  char *p = shim_devm_zalloc (d, strlen (buf) + 1);
  if (p)
    memcpy (p, buf, strlen (buf) + 1);
  return p;
}

struct kmem_cache *shim_kmem_cache_create (const char *name, size_t size)
{
  if (shim_take_failure (&shim_fail_kmem_create))
    return NULL;
  struct kmem_cache *c = calloc (1, sizeof (*c));
  if (!c)
    return NULL;
  c->name = name;
  c->size = size;
  shim_cache_live++;
  return c;
}

void *shim_kmem_cache_zalloc (struct kmem_cache *c, gfp_t gfp)
{
  (void)gfp;
  if (!c)
    hegel_fail_with_origin ("shim: kmem_cache_zalloc on NULL cache", "no cache");
  if (shim_take_failure (&shim_fail_kmem_alloc))
    return NULL;
  void *p = calloc (1, c->size);
  if (p)
    c->live++;
  return p;
}

void shim_kmem_cache_free (struct kmem_cache *c, void *p)
{
  if (!c)
    hegel_fail_with_origin ("shim: kmem_cache_free on NULL cache", "no cache");
  if (!p)
    return;
  c->live--;
  free (p);
}

void shim_kmem_cache_destroy (struct kmem_cache *c)
{
  if (!c)
    return;
  /* the kernel complains ("objects remaining") when a cache still has
  ** objects; that is a leak by the caller */
  if (c->live != 0)
    shim_warn (__FILE__, __LINE__, "kmem_cache_destroy with objects remaining");
  shim_cache_live--;
  free (c);
}

struct dma_pool *shim_dma_pool_create (const char *name, struct device *d, size_t size,
                                       size_t align, size_t boundary)
{
  (void)name; (void)d; (void)size; (void)align; (void)boundary;
  if (shim_take_failure (&shim_fail_pool))
    return NULL;
  struct dma_pool *p = calloc (1, sizeof (*p));
  if (p)
    shim_pool_live++;
  return p;
}

void shim_dma_pool_destroy (struct dma_pool *p)
{
  if (!p)
    return;
  shim_pool_live--;
  free (p);
}

static dma_addr_t shim_coherent_base = 0x00007a5000000000ULL;

void *shim_dma_alloc_coherent (struct device *d, size_t size, dma_addr_t *h, gfp_t gfp)
{
  (void)d; (void)gfp;
  if (shim_take_failure (&shim_fail_coherent))
    return NULL;
  void *p = aligned_alloc (4096, (size + 4095) & ~(size_t)4095);
  if (!p)
    return NULL;
  memset (p, 0, size);
  *h = shim_coherent_base;
  shim_coherent_base += 0x100000;
  shim_coherent_live++;
  return p;
}

void shim_dma_free_coherent (struct device *d, size_t size, void *cpu, dma_addr_t h)
{
  (void)d; (void)size; (void)h;
  if (!cpu)
    return;
  shim_coherent_live--;
  free (cpu);
}

/* ---- IRQ ---- */

static irq_handler_t shim_irq_handler;
static void *shim_irq_dev;
static unsigned int shim_irq_num;

int shim_request_irq (unsigned int irq, irq_handler_t h, unsigned long flags, const char *name,
                      void *dev)
{
  (void)flags; (void)name;
  if (shim_take_failure (&shim_fail_irq))
    return -EBUSY;
  shim_irq_handler = h;
  shim_irq_dev = dev;
  shim_irq_num = irq;
  shim_irq_live++;
  return 0;
}

void shim_free_irq (unsigned int irq, void *dev)
{
  (void)irq; (void)dev;
  if (shim_irq_live <= 0)
    shim_warn (__FILE__, __LINE__, "free_irq of an IRQ that is not requested");
  shim_irq_live--;
  shim_irq_handler = NULL;
}

int shim_dma_async_device_register (struct dma_device *d)
{
  (void)d;
  if (shim_take_failure (&shim_fail_register))
    return -ENOMEM;
  shim_registered++;
  return 0;
}

void shim_dma_async_device_unregister (struct dma_device *d)
{
  (void)d;
  shim_registered--;
}

/* ptdma-debugfs.c is not compiled in */
void ptdma_debugfs_setup (struct pt_device *pt) { (void)pt; }

/* ---- the client model ---- */

#define MAX_CDESC 64

struct cdesc {
  struct dma_async_tx_descriptor *tx; /* NULL once the driver may have freed it */
  dma_cookie_t cookie;
  u64 src, dst;
  size_t len;
  unsigned long flags;
  bool is_intr;      /* prepared with device_prep_dma_interrupt */
  bool submitted, issued, terminated;
  bool hw_started;   /* its command reached the hardware FIFO */
  bool hw_done;      /* the hardware finished its command */
  bool hw_error;     /* ... with an error */
  int callbacks;
  bool cb_before_hw; /* a callback ran before hw_done */
  int cb_seq;
};

static struct cdesc cl[MAX_CDESC];
static int ncl;
static int cb_seq_next;

static void client_cb (void *param)
{
  struct cdesc *c = param;
  c->callbacks++;
  if (!c->is_intr && !c->hw_done)
    c->cb_before_hw = true;
  c->cb_seq = cb_seq_next++;
}

/* ---- MMIO and the mock PT queue ---- */

#define SHIM_REG_SPACE 0x8000
static u8 shim_regs[SHIM_REG_SPACE] __attribute__ ((aligned (64)));
static bool shim_mmio_pt = true; /* PT semantics: W1C status, tail hook */
static struct pt_device *hw_pt;

#define QOFF(o) (CMD_Q_STATUS_INCR + (o))
#define QREG(o) (*(u32 *)(shim_regs + QOFF (o)))

struct hw_cmd {
  struct ptdma_desc d;
  int owner; /* index in cl[], -1 if unknown */
};

#define HW_FIFO 256
static struct hw_cmd hw_fifo[HW_FIFO];
static int hw_head, hw_count;
static unsigned int hw_tail_idx;
static int hw_cmds_total;
static int hw_pushed_while_paused;
static bool client_paused;
static struct ptdma_desc hw_last; /* the last descriptor the hardware took */

static int cl_find_by_desc (const struct ptdma_desc *d)
{
  for (int i = 0; i < ncl; i++) {
    if (cl[i].is_intr || cl[i].hw_started)
      continue;
    if (lower_32_bits (cl[i].src) == d->src_lo && lower_32_bits (cl[i].dst) == d->dst_lo)
      return i;
  }
  return -1;
}

static void hw_tail_written (u32 v)
{
  if (!hw_pt || !hw_pt->cmd_q.qbase)
    return;
  u32 base = lower_32_bits (hw_pt->cmd_q.qbase_dma);
  u32 off = v - base;
  if (off % Q_DESC_SIZE != 0 || off / Q_DESC_SIZE >= CMD_Q_LEN)
    hegel_fail_with_origin ("ptdma: tail register outside the command queue",
                            "tail register outside the command queue");
  unsigned int idx = off / Q_DESC_SIZE;
  while (hw_tail_idx != idx) {
    if (hw_count >= HW_FIFO)
      hegel_fail_with_origin ("shim: hw fifo overflow", "hw fifo overflow");
    struct hw_cmd *c = &hw_fifo[(hw_head + hw_count) % HW_FIFO];
    memcpy (&c->d, &hw_pt->cmd_q.qbase[hw_tail_idx], sizeof (c->d));
    hw_last = c->d;
    c->owner = cl_find_by_desc (&c->d);
    if (c->owner >= 0)
      cl[c->owner].hw_started = true;
    if (client_paused)
      hw_pushed_while_paused++;
    hw_count++;
    hw_cmds_total++;
    hw_tail_idx = (hw_tail_idx + 1) % CMD_Q_LEN;
  }
}

void shim_iowrite32 (u32 v, void *addr)
{
  ptrdiff_t off = (u8 *)addr - shim_regs;
  if (off < 0 || off + 4 > SHIM_REG_SPACE)
    hegel_fail_with_origin ("shim: MMIO write outside the BAR", "MMIO write outside the BAR");
  if (shim_mmio_pt && off == QOFF (CMD_Q_INTERRUPT_STATUS_BASE)) {
    *(u32 *)(shim_regs + off) &= ~v; /* write 1 to clear */
    return;
  }
  *(u32 *)(shim_regs + off) = v;
  if (shim_mmio_pt && off == QOFF (CMD_Q_TAIL_LO_BASE))
    hw_tail_written (v);
}

u32 shim_ioread32 (void *addr)
{
  ptrdiff_t off = (u8 *)addr - shim_regs;
  if (off < 0 || off + 4 > SHIM_REG_SPACE)
    hegel_fail_with_origin ("shim: MMIO read outside the BAR", "MMIO read outside the BAR");
  return *(u32 *)(shim_regs + off);
}

static bool hw_irq_enabled (void)
{
  return (QREG (CMD_Q_INT_ENABLE_BASE) & INT_COMPLETION) != 0;
}

/* Finish the oldest hardware command.  err_code 0 = success; otherwise the
** queue status register reports it (low 6 bits, CMD_Q_ERROR) with
** INT_ERROR.  Raises the IRQ when queue interrupts are enabled (or when
** force_irq).  Returns the owner index, -1 if none, -2 if nothing was in
** flight. */
static int hw_complete (u32 err_code, bool force_irq)
{
  if (hw_count == 0)
    return -2;
  struct hw_cmd *c = &hw_fifo[hw_head];
  hw_head = (hw_head + 1) % HW_FIFO;
  hw_count--;
  int owner = c->owner;
  if (owner >= 0) {
    cl[owner].hw_done = true;
    cl[owner].hw_error = err_code != 0;
  }
  QREG (CMD_Q_STATUS_BASE) = err_code;
  QREG (CMD_Q_INTERRUPT_STATUS_BASE) |= INT_COMPLETION | (err_code ? INT_ERROR : 0);
  if ((force_irq || hw_irq_enabled ()) && shim_irq_handler)
    shim_irq_handler ((int)shim_irq_num, shim_irq_dev);
  return owner;
}

/* ---- device setup ---- */

/* pt_device / ae4_device have ____cacheline_aligned members: give them
** 64-byte aligned storage so UBSan's alignment checks stay quiet. */
static void *shim_zalloc_aligned (size_t n)
{
  size_t sz = (n + 63) & ~(size_t)63;
  void *p = aligned_alloc (64, sz);
  if (!p) {
    hegel_health_fail ("aligned_alloc failed");
    abort ();
  }
  memset (p, 0, sz);
  return p;
}

static struct device shim_device = { .name = "0000:03:00.2" };

static void shim_reset (void)
{
  memset (shim_regs, 0, sizeof (shim_regs));
  shim_mmio_pt = true;
  hw_pt = NULL;
  hw_head = hw_count = 0;
  hw_tail_idx = 0;
  hw_cmds_total = 0;
  hw_pushed_while_paused = 0;
  client_paused = false;
  shim_fail_devm = shim_fail_kmem_create = shim_fail_kmem_alloc = -1;
  shim_fail_pool = shim_fail_coherent = shim_fail_irq = shim_fail_register = -1;
  shim_devm_live = shim_pool_live = shim_coherent_live = shim_cache_live = 0;
  shim_irq_live = 0;
  shim_registered = 0;
  shim_irq_handler = NULL;
  shim_log_count = 0;
  shim_last_log[0] = 0;
  memset (cl, 0, sizeof (cl));
  ncl = 0;
  cb_seq_next = 0;
}

/* A PT (not AE4) device, initialised by the driver's own pt_core_init(). */
static struct pt_device *pt_setup (void)
{
  shim_reset ();
  struct pt_device *pt = shim_zalloc_aligned (sizeof (*pt));
  pt->dev = &shim_device;
  pt->io_regs = shim_regs;
  pt->pt_irq = 42;
  pt->ver = 0;
  INIT_LIST_HEAD (&pt->cmd);
  hw_pt = pt;
  int ret = pt_core_init (pt);
  if (ret != 0) {
    hegel_health_fail ("pt_core_init failed without injected failures");
    abort ();
  }
  return pt;
}

static struct dma_chan *pt_chan (struct pt_device *pt)
{
  return &pt->pt_dma_chan->vc.chan;
}

/* Prepare + submit one memcpy (or interrupt) descriptor; returns its index. */
static int client_prep (struct pt_device *pt, bool intr, size_t len, unsigned long flags)
{
  struct dma_chan *chan = pt_chan (pt);
  if (ncl >= MAX_CDESC)
    return -1;
  struct cdesc *c = &cl[ncl];
  memset (c, 0, sizeof (*c));
  /* unique, 48-bit (the device's DMA mask), 64-byte aligned addresses */
  c->src = 0x0000100000000000ULL + (u64)ncl * 0x10000ULL;
  c->dst = 0x0000200000000000ULL + (u64)ncl * 0x10000ULL;
  c->len = len;
  c->flags = flags;
  c->is_intr = intr;
  struct dma_async_tx_descriptor *tx =
    intr ? pt->dma_dev.device_prep_dma_interrupt (chan, flags)
         : pt->dma_dev.device_prep_dma_memcpy (chan, c->dst, c->src, len, flags);
  if (!tx)
    return -1;
  c->tx = tx;
  tx->callback = client_cb;
  tx->callback_param = c;
  c->cookie = tx->tx_submit (tx);
  c->submitted = true;
  return ncl++;
}

static void client_issue (struct pt_device *pt)
{
  for (int i = 0; i < ncl; i++)
    if (cl[i].submitted && !cl[i].terminated)
      cl[i].issued = true;
  pt->dma_dev.device_issue_pending (pt_chan (pt));
}

/* After terminate_all every descriptor not yet completed is gone. */
static void client_terminate (struct pt_device *pt)
{
  pt->dma_dev.device_terminate_all (pt_chan (pt));
  pt->dma_dev.device_synchronize (pt_chan (pt));
  for (int i = 0; i < ncl; i++) {
    if (cl[i].callbacks == 0)
      cl[i].terminated = true;
    cl[i].tx = NULL;
  }
}

static enum dma_status client_status (struct pt_device *pt, int i)
{
  struct dma_tx_state st;
  return pt->dma_dev.device_tx_status (pt_chan (pt), cl[i].cookie, &st);
}

/* Tear the device down the way a client + remove would. */
static void pt_teardown (struct pt_device *pt)
{
  pt->dma_dev.device_terminate_all (pt_chan (pt));
  pt->dma_dev.device_free_chan_resources (pt_chan (pt));
  pt_core_destroy (pt);
}

#endif /* PTDMA_HARNESS_H */
