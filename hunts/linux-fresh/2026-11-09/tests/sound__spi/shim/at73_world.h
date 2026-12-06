/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* A fake kernel for sound/spi/at73c213.c.
**
** Just enough of clk, spi, irq, the ALSA card / device / pcm / control
** core and the Atmel SSC to run the driver in userspace.  Every resource
** the driver takes is counted (clock enables, irq, ssc, cards, devices,
** pcms, controls), every misuse is counted (clock underflow, freeing an
** irq that is not held, ...), and every failable call goes through one
** fail-at-N counter (at73w.fail_at), so a single drawn integer picks which
** call fails.
**
** The test includes this header, then the driver .c (AT73_SRC), so the
** driver's static functions are reachable.  The driver's own #includes all
** land on empty shims that include this file again (guarded).  The SSC
** register layout and the board-info struct come from the real kernel
** headers (AT73_SSC_H, AT73_BOARD_H, paths set by the Makefile). */
#ifndef AT73_WORLD_H
#define AT73_WORLD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

/* ---- basic kernel types and macros ---- */

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef uint64_t dma_addr_t;
typedef unsigned long snd_pcm_uframes_t;
typedef long snd_pcm_sframes_t;

#define __iomem
#define __must_check

#ifndef CONFIG_SND_AT73C213_TARGET_BITRATE
#define CONFIG_SND_AT73C213_TARGET_BITRATE 48000
#endif

#ifndef ENOENT
#define ENOENT  2
#endif
#ifndef EIO
#define EIO     5
#endif
#ifndef ENXIO
#define ENXIO   6
#endif
#ifndef E2BIG
#define E2BIG   7
#endif
#ifndef ENOMEM
#define ENOMEM 12
#endif
#ifndef EBUSY
#define EBUSY  16
#endif
#ifndef EINVAL
#define EINVAL 22
#endif

#define MAX_ERRNO 4095
static inline bool IS_ERR (const void *p)
{
  return (unsigned long) p >= (unsigned long) -MAX_ERRNO;
}
static inline long PTR_ERR (const void *p) { return (long) p; }
static inline void *ERR_PTR (long e) { return (void *) e; }

#ifndef ARRAY_SIZE
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#endif

typedef struct { int dummy; } spinlock_t;
struct mutex { int dummy; };
#define spin_lock_init(l) ((void) (l))
#define mutex_init(m)     ((void) (m))
/* guard(spinlock)(&lock);  ->  (void)(&lock); */
#define guard(_name) (void)
#define scoped_guard(_name, ...) \
  for (int at73__sg = ((void) (__VA_ARGS__), 1); at73__sg; at73__sg = 0)

static inline void msleep (unsigned int ms) { (void) ms; }

#define dev_info(dev, ...) ((void) (dev))
#define dev_dbg(dev, ...)  ((void) (dev))

struct module;
#define THIS_MODULE ((struct module *) 0)
#define MODULE_AUTHOR(x)      extern int at73__modinfo_unused
#define MODULE_DESCRIPTION(x) extern int at73__modinfo_unused
#define MODULE_LICENSE(x)     extern int at73__modinfo_unused
#define module_spi_driver(d)  extern int at73__modinfo_unused

struct list_head { struct list_head *next, *prev; };

struct device {
  void *platform_data;
  void *driver_data;
};
static inline void *dev_get_drvdata (const struct device *d) { return d->driver_data; }
static inline void dev_set_drvdata (struct device *d, void *p) { d->driver_data = p; }

struct platform_device { struct device dev; };

struct dev_pm_ops {
  int (*suspend) (struct device *);
  int (*resume)  (struct device *);
};
#define DEFINE_SIMPLE_DEV_PM_OPS(name, s, r) \
  const struct dev_pm_ops name = { .suspend = (s), .resume = (r) }

struct device_driver {
  const char *name;
  const struct dev_pm_ops *pm;
};

/* ---- clocks ---- */

enum {
  AT73_ROUND_EXACT = 0,   /* clk_round_rate returns the request */
  AT73_ROUND_DIVIDER,     /* parent / n, nearest n >= 1 */
  AT73_ROUND_STEP,        /* rounds down to a multiple of step */
  AT73_ROUND_ZERO,        /* the clock can't make any rate: returns 0 */
  AT73_ROUND_ERROR,       /* returns -EINVAL */
};

struct clk {
  unsigned long rate;
  int enable_count;
  int round_mode;
  unsigned long parent;   /* AT73_ROUND_DIVIDER */
  unsigned long step;     /* AT73_ROUND_STEP */
  int set_calls;
};

/* ---- the Atmel SSC (real register layout) ---- */

#define AT73_MMIO_BYTES 0x200

/* __raw_readl / __raw_writel are used by the real header's macros only at
** expansion time, in the driver; declare them before it. */
static inline u32  __raw_readl (const volatile void *addr);
static inline void __raw_writel (u32 v, volatile void *addr);

#include AT73_SSC_H

/* ---- SPI ---- */

struct spi_device { struct device dev; };

struct spi_driver {
  struct device_driver driver;
  int  (*probe)  (struct spi_device *);
  void (*remove) (struct spi_device *);
};

struct spi_transfer {
  const void *tx_buf;
  void *rx_buf;
  unsigned int len;
  unsigned int cs_change;
  struct spi_transfer *at73_next;
};

struct spi_message { struct spi_transfer *at73_first; };

static inline void spi_message_init (struct spi_message *m) { m->at73_first = NULL; }
static inline void spi_message_add_tail (struct spi_transfer *t, struct spi_message *m)
{
  struct spi_transfer **pp = &m->at73_first;
  while (*pp)
    pp = &(*pp)->at73_next;
  t->at73_next = NULL;
  *pp = t;
}

/* ---- IRQ ---- */

typedef int irqreturn_t;
#define IRQ_NONE    0
#define IRQ_HANDLED 1
typedef irqreturn_t (*irq_handler_t) (int, void *);

/* ---- ALSA ---- */

#define SNDRV_PCM_INFO_INTERLEAVED     0x00000100
#define SNDRV_PCM_INFO_BLOCK_TRANSFER  0x00010000
#define SNDRV_PCM_FMTBIT_S16_BE        (1ULL << 3)
#define SNDRV_PCM_RATE_CONTINUOUS      (1U << 30)
#define SNDRV_PCM_TRIGGER_STOP   0
#define SNDRV_PCM_TRIGGER_START  1
#define SNDRV_PCM_STREAM_PLAYBACK 0
#define SNDRV_DMA_TYPE_DEV 2
#define SNDRV_PCM_HW_PARAM_PERIODS 10
#define SNDRV_CTL_ELEM_TYPE_BOOLEAN 1
#define SNDRV_CTL_ELEM_TYPE_INTEGER 2
#define SNDRV_CTL_ELEM_IFACE_MIXER  2
#define SNDRV_DEV_LOWLEVEL 0

struct snd_card;
struct snd_kcontrol;
struct snd_device;

struct snd_device_ops { int (*dev_free) (struct snd_device *dev); };
struct snd_device {
  void *device_data;
  const struct snd_device_ops *ops;
};

struct snd_pcm_hardware {
  unsigned int info;
  u64 formats;
  unsigned int rates;
  unsigned int rate_min, rate_max;
  unsigned int channels_min, channels_max;
  size_t buffer_bytes_max;
  size_t period_bytes_min, period_bytes_max;
  unsigned int periods_min, periods_max;
  size_t fifo_size;
};

struct snd_pcm_runtime {
  struct snd_pcm_hardware hw;
  snd_pcm_uframes_t period_size;
  snd_pcm_uframes_t buffer_size;
  unsigned int periods;
  unsigned int channels;
  unsigned int frame_bits;
  dma_addr_t dma_addr;
};

struct snd_pcm_substream {
  void *private_data;
  struct snd_pcm_runtime *runtime;
};

struct snd_pcm_hw_params { unsigned int channels; };
#define params_channels(p) ((p)->channels)

struct snd_pcm_ops {
  int (*open)      (struct snd_pcm_substream *);
  int (*close)     (struct snd_pcm_substream *);
  int (*hw_params) (struct snd_pcm_substream *, struct snd_pcm_hw_params *);
  int (*prepare)   (struct snd_pcm_substream *);
  int (*trigger)   (struct snd_pcm_substream *, int);
  snd_pcm_uframes_t (*pointer) (struct snd_pcm_substream *);
};

struct snd_pcm {
  void *private_data;
  unsigned int info_flags;
  char name[80];
  const struct snd_pcm_ops *playback_ops;
};

static inline ssize_t frames_to_bytes (struct snd_pcm_runtime *rt, snd_pcm_sframes_t size)
{
  return size * rt->frame_bits / 8;
}
static inline snd_pcm_sframes_t bytes_to_frames (struct snd_pcm_runtime *rt, ssize_t size)
{
  return size * 8 / rt->frame_bits;
}

struct snd_ctl_elem_value {
  union { struct { long value[128]; } integer; } value;
};
struct snd_ctl_elem_info {
  int type;
  unsigned int count;
  union { struct { long min, max, step; } integer; } value;
};

typedef int snd_kcontrol_info_t (struct snd_kcontrol *, struct snd_ctl_elem_info *);
typedef int snd_kcontrol_get_t  (struct snd_kcontrol *, struct snd_ctl_elem_value *);
typedef int snd_kcontrol_put_t  (struct snd_kcontrol *, struct snd_ctl_elem_value *);

struct snd_kcontrol_new {
  int iface;
  const char *name;
  unsigned int index;
  snd_kcontrol_info_t *info;
  snd_kcontrol_get_t *get;
  snd_kcontrol_put_t *put;
  unsigned long private_value;
};

struct snd_kcontrol {
  unsigned int numid;
  const struct snd_kcontrol_new *tmpl;
  unsigned long private_value;
  void *private_data;
  struct snd_kcontrol *at73_next;
};

#define snd_kcontrol_chip(k)       ((k)->private_data)
#define snd_pcm_substream_chip(s)  ((s)->private_data)

#define AT73_MAX_DEVS 8
#define AT73_MAX_PCMS 4

struct snd_card {
  void *private_data;
  char driver[16];
  char shortname[32];
  char longname[80];
  char mixername[80];
  struct snd_kcontrol *at73_controls;
  unsigned int last_numid;
  int n_controls;
  struct snd_device *at73_devs[AT73_MAX_DEVS];
  int n_devs;
  struct snd_pcm *at73_pcms[AT73_MAX_PCMS];
  int n_pcms;
  int registered;
};

/* ---- the world ---- */

struct at73_world {
  /* fail-at-N: the fail_at-th failable call (1-based) fails; 0 = none */
  int fail_at;
  int ops;
  int failed_op;
  const char *failed_what;

  struct clk ssc_clk, dac_clk;
  int clk_underflow;

  /* the DAC, as seen through SPI */
  u8 dac_regs[256];
  int spi_calls, spi_writes, spi_bad_len, spi_bad_reg;
  uint64_t spi_fail_mask;   /* bit i set: the i-th spi_sync fails (i < 64) */

  /* the SSC */
  u32 mmio[AT73_MMIO_BYTES / 4];
  u32 imr;
  int tx_enabled, pdc_enabled;
  int mmio_bad;
  struct ssc_device ssc;
  struct platform_device ssc_pdev;
  int ssc_irq;
  int ssc_held, ssc_bad_free;

  /* the irq line */
  int irq_requested, irq_bad_free;
  irq_handler_t irq_handler;
  void *irq_dev;

  /* ALSA objects alive */
  int cards_live, devs_live, pcms_live, ctl_live;
  int dev_bad_free, ctl_bad_remove;
  int period_elapsed;
};

static struct at73_world at73w;

static inline void at73_world_reset (void)
{
  memset (&at73w, 0, sizeof at73w);
  at73w.ssc_irq = 42;
  at73w.ssc_clk.rate = 60000000UL;
  at73w.dac_clk.rate = 12288000UL;
}

static inline int at73_fail (const char *what)
{
  at73w.ops++;
  if (at73w.fail_at && at73w.ops == at73w.fail_at) {
    at73w.failed_op = at73w.ops;
    at73w.failed_what = what;
    return 1;
  }
  return 0;
}

/* ---- clk ---- */

static inline unsigned long clk_get_rate (struct clk *c) { return c->rate; }

static inline int clk_enable (struct clk *c)
{
  if (at73_fail ("clk_enable"))
    return -EIO;
  c->enable_count++;
  return 0;
}

static inline void clk_disable (struct clk *c)
{
  if (c->enable_count <= 0) {
    at73w.clk_underflow++;
    return;
  }
  c->enable_count--;
}

static inline long clk_round_rate (struct clk *c, unsigned long rate)
{
  switch (c->round_mode) {
  case AT73_ROUND_EXACT:
    return (long) rate;
  case AT73_ROUND_DIVIDER: {
    unsigned long n;
    if (rate == 0)
      return 0;
    n = (c->parent + rate / 2) / rate;
    if (n == 0)
      n = 1;
    return (long) (c->parent / n);
  }
  case AT73_ROUND_STEP:
    if (c->step == 0)
      return (long) rate;
    return (long) (rate - rate % c->step);
  case AT73_ROUND_ZERO:
    return 0;
  default:
    return -EINVAL;
  }
}

static inline int clk_set_rate (struct clk *c, unsigned long rate)
{
  if (at73_fail ("clk_set_rate"))
    return -EIO;
  c->rate = rate;
  c->set_calls++;
  return 0;
}

/* ---- SSC MMIO ---- */

static inline size_t at73_mmio_off (const volatile void *addr)
{
  uintptr_t a = (uintptr_t) addr, b = (uintptr_t) at73w.mmio;
  if (a < b || a - b >= AT73_MMIO_BYTES || ((a - b) & 3)) {
    at73w.mmio_bad++;
    return (size_t) -1;
  }
  return a - b;
}

static inline u32 __raw_readl (const volatile void *addr)
{
  size_t off = at73_mmio_off (addr);
  if (off == (size_t) -1)
    return 0;
  if (off == SSC_IMR)
    return at73w.imr;
  return at73w.mmio[off / 4];
}

static inline void __raw_writel (u32 v, volatile void *addr)
{
  size_t off = at73_mmio_off (addr);
  if (off == (size_t) -1)
    return;
  at73w.mmio[off / 4] = v;
  if (off == SSC_IER)
    at73w.imr |= v;
  else if (off == SSC_IDR)
    at73w.imr &= ~v;
  else if (off == SSC_CR) {
    if (v & SSC_BIT (CR_TXEN))
      at73w.tx_enabled = 1;
    if (v & SSC_BIT (CR_TXDIS))
      at73w.tx_enabled = 0;
  } else if (off == SSC_PDC_PTCR) {
    if (v & SSC_BIT (PDC_PTCR_TXTEN))
      at73w.pdc_enabled = 1;
    if (v & SSC_BIT (PDC_PTCR_TXTDIS))
      at73w.pdc_enabled = 0;
  }
}

struct ssc_device *ssc_request (unsigned int ssc_num)
{
  (void) ssc_num;
  if (at73_fail ("ssc_request"))
    return ERR_PTR (-EBUSY);
  if (at73w.ssc_held)
    return ERR_PTR (-EBUSY);
  at73w.ssc_held++;
  at73w.ssc.regs = (void *) at73w.mmio;
  at73w.ssc.clk = &at73w.ssc_clk;
  at73w.ssc.irq = at73w.ssc_irq;
  at73w.ssc.pdev = &at73w.ssc_pdev;
  return &at73w.ssc;
}

void ssc_free (struct ssc_device *ssc)
{
  (void) ssc;
  if (!at73w.ssc_held)
    at73w.ssc_bad_free++;
  else
    at73w.ssc_held--;
}

/* ---- SPI ---- */

static inline int spi_sync (struct spi_device *spi, struct spi_message *m)
{
  int idx = at73w.spi_calls++;
  struct spi_transfer *t;
  (void) spi;
  if (idx < 64 && ((at73w.spi_fail_mask >> idx) & 1))
    return -EIO;
  if (at73_fail ("spi_sync"))
    return -EIO;
  for (t = m->at73_first; t; t = t->at73_next) {
    const u8 *tx = t->tx_buf;
    if (t->len != 2 || !tx) {
      at73w.spi_bad_len++;
      continue;
    }
    if (tx[0] >= 0x12)
      at73w.spi_bad_reg++;
    at73w.dac_regs[tx[0]] = tx[1];
    at73w.spi_writes++;
  }
  return 0;
}

/* ---- IRQ ---- */

static inline int request_irq (unsigned int irq, irq_handler_t h, unsigned long flags,
                               const char *name, void *dev)
{
  (void) flags; (void) name;
  if (at73_fail ("request_irq"))
    return -EBUSY;
  if (at73w.irq_requested)
    return -EBUSY;
  at73w.irq_requested = 1;
  at73w.irq_handler = h;
  at73w.irq_dev = dev;
  (void) irq;
  return 0;
}

static inline const void *free_irq (unsigned int irq, void *dev)
{
  if (irq >= 1024)              /* irq_to_desc() is NULL: silently nothing */
    return NULL;
  if (!at73w.irq_requested || (int) irq != at73w.ssc_irq || dev != at73w.irq_dev) {
    at73w.irq_bad_free++;       /* the kernel WARNs: already-free IRQ */
    return NULL;
  }
  at73w.irq_requested = 0;
  return NULL;
}

/* ---- strings ---- */

static inline ssize_t at73_strscpy (char *dst, const char *src, size_t size)
{
  size_t n;
  if (size == 0)
    return -E2BIG;
  n = strnlen (src, size);
  if (n >= size) {
    memcpy (dst, src, size - 1);
    dst[size - 1] = '\0';
    return -E2BIG;
  }
  memcpy (dst, src, n + 1);
  return (ssize_t) n;
}
#define strscpy(d, s) at73_strscpy ((d), (s), sizeof (d))

/* ---- ALSA core ---- */

static inline int snd_ctl_boolean_mono_info (struct snd_kcontrol *k, struct snd_ctl_elem_info *u)
{
  (void) k;
  u->type = SNDRV_CTL_ELEM_TYPE_BOOLEAN;
  u->count = 1;
  u->value.integer.min = 0;
  u->value.integer.max = 1;
  return 0;
}

static inline struct snd_kcontrol *snd_ctl_new1 (const struct snd_kcontrol_new *n, void *priv)
{
  struct snd_kcontrol *k;
  if (at73_fail ("snd_ctl_new1"))
    return NULL;
  k = calloc (1, sizeof *k);
  if (!k)
    abort ();
  k->tmpl = n;
  k->private_value = n->private_value;
  k->private_data = priv;
  at73w.ctl_live++;
  return k;
}

static inline void at73_ctl_destroy (struct snd_kcontrol *k)
{
  free (k);
  at73w.ctl_live--;
}

static inline int snd_ctl_add (struct snd_card *card, struct snd_kcontrol *k)
{
  if (!k)
    return -EINVAL;
  if (at73_fail ("snd_ctl_add")) {
    at73_ctl_destroy (k);       /* the kernel frees the control on error */
    return -ENOMEM;
  }
  k->numid = ++card->last_numid;
  k->at73_next = card->at73_controls;
  card->at73_controls = k;
  card->n_controls++;
  return 0;
}

static inline struct snd_kcontrol *snd_ctl_find_numid (struct snd_card *card, unsigned int numid)
{
  struct snd_kcontrol *k;
  for (k = card->at73_controls; k; k = k->at73_next)
    if (k->numid == numid)
      return k;
  return NULL;
}

static inline int snd_ctl_remove (struct snd_card *card, struct snd_kcontrol *k)
{
  struct snd_kcontrol **pp;
  if (!k)
    return -EINVAL;
  for (pp = &card->at73_controls; *pp; pp = &(*pp)->at73_next)
    if (*pp == k) {
      *pp = k->at73_next;
      card->n_controls--;
      at73_ctl_destroy (k);
      return 0;
    }
  at73w.ctl_bad_remove++;
  return -ENOENT;
}

static inline int snd_card_new (struct device *parent, int idx, const char *xid,
                                struct module *module, int extra_size,
                                struct snd_card **card_ret)
{
  struct snd_card *card;
  (void) parent; (void) idx; (void) xid; (void) module;
  *card_ret = NULL;
  if (at73_fail ("snd_card_new"))
    return -ENOMEM;
  card = calloc (1, sizeof *card);
  if (!card)
    abort ();
  card->private_data = calloc (1, extra_size > 0 ? (size_t) extra_size : 1);
  if (!card->private_data)
    abort ();
  at73w.cards_live++;
  *card_ret = card;
  return 0;
}

static inline int snd_card_register (struct snd_card *card)
{
  if (at73_fail ("snd_card_register"))
    return -ENOMEM;
  card->registered = 1;
  return 0;
}

static inline int snd_device_new (struct snd_card *card, int type, void *data,
                                  const struct snd_device_ops *ops)
{
  struct snd_device *d;
  (void) type;
  if (at73_fail ("snd_device_new"))
    return -ENOMEM;
  if (card->n_devs >= AT73_MAX_DEVS)
    abort ();
  d = calloc (1, sizeof *d);
  if (!d)
    abort ();
  d->device_data = data;
  d->ops = ops;
  card->at73_devs[card->n_devs++] = d;
  at73w.devs_live++;
  return 0;
}

static inline void at73_dev_destroy (struct snd_card *card, int i)
{
  struct snd_device *d = card->at73_devs[i];
  if (d->ops && d->ops->dev_free)
    d->ops->dev_free (d);
  free (d);
  memmove (&card->at73_devs[i], &card->at73_devs[i + 1],
           (size_t) (card->n_devs - i - 1) * sizeof card->at73_devs[0]);
  card->n_devs--;
  at73w.devs_live--;
}

static inline void snd_device_free (struct snd_card *card, void *data)
{
  int i;
  for (i = 0; i < card->n_devs; i++)
    if (card->at73_devs[i]->device_data == data) {
      at73_dev_destroy (card, i);
      return;
    }
  at73w.dev_bad_free++;
}

static inline int snd_pcm_new (struct snd_card *card, const char *id, int device,
                               int playback_count, int capture_count, struct snd_pcm **rpcm)
{
  struct snd_pcm *pcm;
  (void) id; (void) device; (void) playback_count; (void) capture_count;
  if (rpcm)
    *rpcm = NULL;
  if (at73_fail ("snd_pcm_new"))
    return -ENOMEM;
  if (card->n_pcms >= AT73_MAX_PCMS)
    abort ();
  pcm = calloc (1, sizeof *pcm);
  if (!pcm)
    abort ();
  card->at73_pcms[card->n_pcms++] = pcm;
  at73w.pcms_live++;
  if (rpcm)
    *rpcm = pcm;
  return 0;
}

static inline void snd_pcm_set_ops (struct snd_pcm *pcm, int direction,
                                    const struct snd_pcm_ops *ops)
{
  (void) direction;
  pcm->playback_ops = ops;
}

static inline int snd_pcm_set_managed_buffer_all (struct snd_pcm *pcm, int type, struct device *data,
                                                  size_t size, size_t max)
{
  (void) pcm; (void) type; (void) data; (void) size; (void) max;
  return 0;
}

static inline int snd_pcm_hw_constraint_integer (struct snd_pcm_runtime *rt, int var)
{
  (void) rt; (void) var;
  return 0;
}

static inline void snd_pcm_period_elapsed (struct snd_pcm_substream *ss)
{
  (void) ss;
  at73w.period_elapsed++;
}

static inline int snd_card_free (struct snd_card *card)
{
  int i;
  if (!card)
    return 0;
  while (card->n_devs > 0)                       /* last added first */
    at73_dev_destroy (card, card->n_devs - 1);
  while (card->at73_controls) {
    struct snd_kcontrol *k = card->at73_controls;
    card->at73_controls = k->at73_next;
    card->n_controls--;
    at73_ctl_destroy (k);
  }
  for (i = 0; i < card->n_pcms; i++) {
    free (card->at73_pcms[i]);
    at73w.pcms_live--;
  }
  free (card->private_data);
  free (card);
  at73w.cards_live--;
  return 0;
}

#endif /* AT73_WORLD_H */
