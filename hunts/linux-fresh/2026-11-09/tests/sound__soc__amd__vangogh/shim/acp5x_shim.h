/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-in for the kernel / ALSA / ASoC headers acp5x-i2s.c and
** acp5x-pcm-dma.c include.  Only what they use, shaped like the kernel's
** (same constants; frames_to_bytes / params_* computed as the kernel
** does), with a few hooks for the tests:
**   - MMIO is plain memory (acp_mmio.mem / size, set by the test: ASan
**     flags an access outside the mapped resource), with optional read /
**     write hooks taking the byte offset into the mapping;
**   - snd_pcm_period_elapsed counts calls per substream;
**   - devm_request_irq remembers the handler. */
#ifndef ACP5X_SHIM_H
#define ACP5X_SHIM_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdio.h>
#include <sys/types.h>
#include <sound/asound.h>       /* the system's uapi: formats, streams, hw_params */

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t  s32;
typedef uint64_t dma_addr_t;
typedef uint64_t resource_size_t;

#define __iomem
#define BIT(n)              (1UL << (n))
#define lower_32_bits(n)    ((u32) ((n) & 0xffffffff))
#define upper_32_bits(n)    ((u32) (((n) >> 16) >> 16))
#define PAGE_SHIFT          12
#define PAGE_SIZE           (1UL << PAGE_SHIFT)
#define PAGE_ALIGN(x)       (((x) + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1))
#define ARRAY_SIZE(a)       (sizeof (a) / sizeof ((a)[0]))
#define IS_ENABLED(x)       0
#define GFP_KERNEL          0
#define cpu_relax()         ((void) 0)
#define udelay(n)           ((void) (n))

/* do_div(n, base): n becomes the quotient, the remainder is returned */
#define do_div(n, base) ({                                  \
      uint32_t __base = (base);                             \
      uint32_t __rem = (uint32_t) ((uint64_t) (n) % __base); \
      (n) = (uint64_t) (n) / __base;                        \
      __rem; })

/* ---- MMIO ---- */

struct acp_mmio_state {
  u8 *mem;
  size_t size;
  u32 (*read_hook) (size_t off, u32 stored);
  void (*write_hook) (size_t off, u32 val);
};
static struct acp_mmio_state acp_mmio;

static inline u32 readl (const volatile void *addr)
{
  u32 v;
  memcpy (&v, (const void *) addr, 4);
  if (acp_mmio.read_hook)
    v = acp_mmio.read_hook ((size_t) ((const u8 *) addr - acp_mmio.mem), v);
  return v;
}

static inline void writel (u32 v, volatile void *addr)
{
  memcpy ((void *) addr, &v, 4);
  if (acp_mmio.write_hook)
    acp_mmio.write_hook ((size_t) ((u8 *) addr - acp_mmio.mem), v);
}

/* ---- devices, resources, drivers ---- */

struct device { void *platform_data; struct device *parent; void *driver_data; };
static inline void *dev_get_drvdata (const struct device *d) { return d->driver_data; }
static inline void dev_set_drvdata (struct device *d, void *p) { d->driver_data = p; }
#define dev_err(dev, ...)  ((void) (dev))
#define dev_info(dev, ...) ((void) (dev))
#define dev_dbg(dev, ...)  ((void) (dev))
#define pr_err(...)        ((void) 0)

#define IORESOURCE_MEM 0x00000200
#define IORESOURCE_IRQ 0x00000400
struct resource { resource_size_t start, end; const char *name; unsigned long flags; };
static inline resource_size_t resource_size (const struct resource *r) { return r->end - r->start + 1; }

struct platform_device { struct device dev; struct resource *res; unsigned int num_res; int irq; };
static inline struct resource *platform_get_resource (struct platform_device *p, unsigned int type,
                                                      unsigned int n)
{
  unsigned int i, k = 0;
  for (i = 0; i < p->num_res; i++)
    if ((p->res[i].flags & type) && k++ == n)
      return &p->res[i];
  return NULL;
}
static inline int platform_get_irq (struct platform_device *p, unsigned int n) { return p->irq; }

struct dev_pm_ops {
  int (*suspend) (struct device *);
  int (*resume) (struct device *);
  int (*runtime_suspend) (struct device *);
  int (*runtime_resume) (struct device *);
  int (*runtime_idle) (struct device *);
};
#define RUNTIME_PM_OPS(s, r, i) .runtime_suspend = (s), .runtime_resume = (r), .runtime_idle = (i),
#define SYSTEM_SLEEP_PM_OPS(s, r) .suspend = (s), .resume = (r),
struct device_driver { const char *name; const struct dev_pm_ops *pm; };
struct platform_driver {
  int (*probe) (struct platform_device *);
  void (*remove) (struct platform_device *);
  struct device_driver driver;
};
#define module_platform_driver(drv) \
  static struct platform_driver *acp5x_shim_driver_##drv __attribute__ ((unused)) = &drv
#define MODULE_AUTHOR(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_LICENSE(x)
#define MODULE_ALIAS(x)

#define devm_kzalloc_obj(dev, T)   calloc (1, sizeof (T))
#define devm_kzalloc(dev, n, gfp)  calloc (1, (n))
#define kzalloc_obj(T, ...)        calloc (1, sizeof (T))
#define kfree(p)                   free (p)
static inline void *devm_ioremap (struct device *d, resource_size_t start, resource_size_t size)
{
  return (void *) (uintptr_t) start;
}

typedef enum { IRQ_NONE = 0, IRQ_HANDLED = 1 } irqreturn_t;
typedef irqreturn_t (*irq_handler_t) (int, void *);
static irq_handler_t acp5x_shim_irq_handler;
static void *acp5x_shim_irq_data;
static inline int devm_request_irq (struct device *d, unsigned int irq, irq_handler_t h,
                                    unsigned long flags, const char *name, void *data)
{
  acp5x_shim_irq_handler = h;
  acp5x_shim_irq_data = data;
  return 0;
}

#define pm_runtime_set_autosuspend_delay(d, n) ((void) (d))
#define pm_runtime_use_autosuspend(d)          ((void) (d))
#define pm_runtime_mark_last_busy(d)           ((void) (d))
#define pm_runtime_set_active(d)               ((void) (d))
#define pm_runtime_enable(d)                   ((void) (d))
#define pm_runtime_disable(d)                  ((void) (d))

/* ---- ALSA PCM ---- */

#define SNDRV_PCM_TRIGGER_STOP          0
#define SNDRV_PCM_TRIGGER_START         1
#define SNDRV_PCM_TRIGGER_PAUSE_PUSH    2
#define SNDRV_PCM_TRIGGER_PAUSE_RELEASE 3
#define SNDRV_PCM_TRIGGER_SUSPEND       4
#define SNDRV_PCM_TRIGGER_RESUME        5
#define SNDRV_PCM_TRIGGER_DRAIN         6

#define _SNDRV_PCM_FMTBIT(fmt)   (1ULL << (int) SNDRV_PCM_FORMAT_##fmt)
#define SNDRV_PCM_FMTBIT_S8      _SNDRV_PCM_FMTBIT (S8)
#define SNDRV_PCM_FMTBIT_U8      _SNDRV_PCM_FMTBIT (U8)
#define SNDRV_PCM_FMTBIT_S16_LE  _SNDRV_PCM_FMTBIT (S16_LE)
#define SNDRV_PCM_FMTBIT_S24_LE  _SNDRV_PCM_FMTBIT (S24_LE)
#define SNDRV_PCM_FMTBIT_S32_LE  _SNDRV_PCM_FMTBIT (S32_LE)

#define SNDRV_PCM_RATE_8000   (1U << 1)
#define SNDRV_PCM_RATE_11025  (1U << 2)
#define SNDRV_PCM_RATE_16000  (1U << 3)
#define SNDRV_PCM_RATE_22050  (1U << 4)
#define SNDRV_PCM_RATE_32000  (1U << 5)
#define SNDRV_PCM_RATE_44100  (1U << 6)
#define SNDRV_PCM_RATE_48000  (1U << 7)
#define SNDRV_PCM_RATE_64000  (1U << 8)
#define SNDRV_PCM_RATE_88200  (1U << 9)
#define SNDRV_PCM_RATE_96000  (1U << 10)
#define SNDRV_PCM_RATE_192000 (1U << 12)
#define SNDRV_PCM_RATE_24000  (1U << 18)
#define SNDRV_PCM_RATE_8000_44100 (SNDRV_PCM_RATE_8000 | SNDRV_PCM_RATE_11025 | \
                                   SNDRV_PCM_RATE_16000 | SNDRV_PCM_RATE_22050 | \
                                   SNDRV_PCM_RATE_32000 | SNDRV_PCM_RATE_44100)
#define SNDRV_PCM_RATE_8000_48000 (SNDRV_PCM_RATE_8000_44100 | SNDRV_PCM_RATE_48000)
#define SNDRV_PCM_RATE_8000_96000 (SNDRV_PCM_RATE_8000_48000 | SNDRV_PCM_RATE_64000 | \
                                   SNDRV_PCM_RATE_88200 | SNDRV_PCM_RATE_96000)

struct snd_pcm_hardware {
  unsigned int info;
  u64 formats;
  unsigned int rates, rate_min, rate_max, channels_min, channels_max;
  size_t buffer_bytes_max, period_bytes_min, period_bytes_max;
  unsigned int periods_min, periods_max;
  size_t fifo_size;
};

struct snd_pcm_runtime {
  void *private_data;
  snd_pcm_uframes_t period_size, buffer_size;
  unsigned int frame_bits;
  struct snd_pcm_hardware hw;
  dma_addr_t dma_addr;
};

struct snd_soc_pcm_runtime;
struct snd_pcm_substream {
  int stream;
  struct snd_pcm_runtime *runtime;
  struct snd_soc_pcm_runtime *soc_rtd;    /* what snd_soc_substream_to_rtd returns */
  int periods_elapsed;                    /* snd_pcm_period_elapsed calls */
};
struct snd_pcm { int dummy; };

static inline ssize_t frames_to_bytes (struct snd_pcm_runtime *r, snd_pcm_sframes_t size)
{
  return size * r->frame_bits / 8;
}
static inline snd_pcm_sframes_t bytes_to_frames (struct snd_pcm_runtime *r, ssize_t size)
{
  return size * 8 / r->frame_bits;
}
static inline void snd_pcm_period_elapsed (struct snd_pcm_substream *s) { s->periods_elapsed++; }
static inline int snd_pcm_hw_constraint_integer (struct snd_pcm_runtime *r, int var) { return 1; }
#define SNDRV_DMA_TYPE_DEV 2
static inline void snd_pcm_set_managed_buffer_all (struct snd_pcm *p, int type, struct device *d,
                                                   size_t size, size_t max) { }

/* hw_params accessors, as include/sound/pcm_params.h computes them */
static inline snd_pcm_format_t params_format (const struct snd_pcm_hw_params *p)
{
  const struct snd_mask *m = &p->masks[SNDRV_PCM_HW_PARAM_FORMAT - SNDRV_PCM_HW_PARAM_FIRST_MASK];
  int i;
  for (i = 0; i < SNDRV_MASK_MAX; i++)
    if (m->bits[i / 32] & (1u << (i % 32)))
      return (snd_pcm_format_t) i;
  return (snd_pcm_format_t) 0;
}
static inline unsigned int params_rate (const struct snd_pcm_hw_params *p)
{
  return p->intervals[SNDRV_PCM_HW_PARAM_RATE - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL].min;
}
static inline unsigned int params_buffer_bytes (const struct snd_pcm_hw_params *p)
{
  return p->intervals[SNDRV_PCM_HW_PARAM_BUFFER_BYTES - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL].min;
}

/* ---- ASoC ---- */

#define SND_SOC_DAI_FORMAT_I2S   1
#define SND_SOC_DAI_FORMAT_DSP_A 4
#define SND_SOC_DAIFMT_I2S       SND_SOC_DAI_FORMAT_I2S
#define SND_SOC_DAIFMT_RIGHT_J   2
#define SND_SOC_DAIFMT_LEFT_J    3
#define SND_SOC_DAIFMT_DSP_A     SND_SOC_DAI_FORMAT_DSP_A
#define SND_SOC_DAIFMT_DSP_B     5
#define SND_SOC_DAIFMT_AC97      6
#define SND_SOC_DAIFMT_PDM       7
#define SND_SOC_POSSIBLE_DAIFMT_I2S   (1 << SND_SOC_DAI_FORMAT_I2S)
#define SND_SOC_POSSIBLE_DAIFMT_DSP_A (1 << SND_SOC_DAI_FORMAT_DSP_A)
#define SND_SOC_DAIFMT_CBP_CFP   (1 << 12)
#define SND_SOC_DAIFMT_CBC_CFP   (2 << 12)
#define SND_SOC_DAIFMT_CBP_CFC   (3 << 12)
#define SND_SOC_DAIFMT_CBC_CFC   (4 << 12)
#define SND_SOC_DAIFMT_BP_FP     SND_SOC_DAIFMT_CBP_CFP
#define SND_SOC_DAIFMT_BC_FC     SND_SOC_DAIFMT_CBC_CFC
#define SND_SOC_DAIFMT_FORMAT_MASK          0x000f
#define SND_SOC_DAIFMT_CLOCK_PROVIDER_MASK  0xf000

struct snd_soc_card { void *drvdata; };
struct snd_soc_component { struct device *dev; };
struct snd_soc_pcm_runtime {
  struct snd_soc_card *card;
  struct snd_pcm *pcm;
  struct snd_soc_component *component;  /* what snd_soc_rtdcom_lookup returns */
};
struct snd_soc_dai { void *drvdata; };

static inline struct snd_soc_pcm_runtime *snd_soc_substream_to_rtd (const struct snd_pcm_substream *s)
{
  return s->soc_rtd;
}
static inline void *snd_soc_card_get_drvdata (struct snd_soc_card *c) { return c->drvdata; }
static inline struct snd_soc_component *snd_soc_rtdcom_lookup (struct snd_soc_pcm_runtime *r,
                                                               const char *name)
{
  return r->component;
}
static inline void *snd_soc_dai_get_drvdata (struct snd_soc_dai *d) { return d->drvdata; }

struct snd_soc_dai_ops {
  int (*hw_params) (struct snd_pcm_substream *, struct snd_pcm_hw_params *, struct snd_soc_dai *);
  int (*trigger) (struct snd_pcm_substream *, int, struct snd_soc_dai *);
  int (*set_fmt) (struct snd_soc_dai *, unsigned int);
  int (*set_tdm_slot) (struct snd_soc_dai *, unsigned int, unsigned int, int, int);
  const u64 *auto_selectable_formats;
  int num_auto_selectable_formats;
};
struct snd_soc_pcm_stream {
  u64 formats;
  unsigned int rates, rate_min, rate_max, channels_min, channels_max;
};
struct snd_soc_dai_driver {
  struct snd_soc_pcm_stream playback, capture;
  const struct snd_soc_dai_ops *ops;
};
struct snd_soc_component_driver {
  const char *name;
  int legacy_dai_naming;
  int (*open) (struct snd_soc_component *, struct snd_pcm_substream *);
  int (*close) (struct snd_soc_component *, struct snd_pcm_substream *);
  int (*hw_params) (struct snd_soc_component *, struct snd_pcm_substream *,
                    struct snd_pcm_hw_params *);
  snd_pcm_uframes_t (*pointer) (struct snd_soc_component *, struct snd_pcm_substream *);
  int (*pcm_new) (struct snd_soc_component *, struct snd_soc_pcm_runtime *);
};
static inline int devm_snd_soc_register_component (struct device *d,
                                                   const struct snd_soc_component_driver *c,
                                                   struct snd_soc_dai_driver *dai, int n)
{
  return 0;
}

/* the external symbol acp5x.h declares (pci-acp5x.c / mach-config) */
struct pci_dev;
#endif
