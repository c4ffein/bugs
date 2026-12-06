/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
 * bshim.h — userspace stand-in for every kernel / ALSA header that
 * sound/soc/bcm/bcm2835-i2s.c includes.  Every shim/<path>.h includes this.
 * Written from the kernel's documented semantics; the DAI format constants
 * are the ABI values of include/uapi/sound/asoc.h and include/sound/soc-dai.h.
 *
 * The regmap is a plain register array that records writes; the clock counts
 * enables and fails the test on an unbalanced enable/disable (the clk core
 * WARNs on those).  dev_warn() is counted, dev_err() too.
 */
#ifndef BSHIM_H
#define BSHIM_H

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>

#include "hegel_c.h"

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t s32;
typedef uint32_t __be32;
typedef uint64_t dma_addr_t;

#define __iomem
#define __init
#define __exit
#define BITS_PER_LONG 64
#define BIT(n) (1UL << (n))
/* the kernel's GENMASK for unsigned long (h, l < BITS_PER_LONG required) */
#define GENMASK(h, l) \
	(((~0UL) - (1UL << (l)) + 1) & (~0UL >> (BITS_PER_LONG - 1 - (h))))
static inline unsigned int hweight_long(unsigned long w) { return __builtin_popcountl(w); }
static inline int ffs(int x) { return __builtin_ffs(x); }
static inline int fls(unsigned int x) { return x ? 32 - __builtin_clz(x) : 0; }
static inline u32 be32_to_cpup(const __be32 *p) { return __builtin_bswap32(*p); }

static inline void *ERR_PTR(long e) { return (void *)e; }
static inline long PTR_ERR(const void *p) { return (long)p; }
static inline bool IS_ERR(const void *p) { return (unsigned long)p >= (unsigned long)-4095; }

/* ---- module / init boilerplate ---- */
#define MODULE_DEVICE_TABLE(t, n) extern int bshim_unused_decl
#define MODULE_ALIAS(s) extern int bshim_unused_decl
#define MODULE_DESCRIPTION(s) extern int bshim_unused_decl
#define MODULE_AUTHOR(s) extern int bshim_unused_decl
#define MODULE_LICENSE(s) extern int bshim_unused_decl
#define module_platform_driver(d) extern int bshim_unused_decl

/* ---- devices ---- */
struct device {
	void *drvdata;
	void *of_node;
};
static int bshim_dev_warns, bshim_dev_errs;
#define dev_warn(d, ...) ((void)(d), bshim_dev_warns++)
#define dev_err(d, ...) ((void)(d), bshim_dev_errs++)
#define dev_dbg(d, ...) ((void)(d))
#define dev_err_probe(d, err, ...) ((void)(d), (int)(err))
static inline void dev_set_drvdata(struct device *d, void *p) { d->drvdata = p; }
struct platform_device { struct device dev; };
struct of_device_id { const char *compatible; const void *data; };
struct device_driver { const char *name; const struct of_device_id *of_match_table; };
struct platform_driver {
	int (*probe)(struct platform_device *);
	struct device_driver driver;
};
#define devm_kzalloc_obj(d, P, ...) calloc(1, sizeof(P))
static inline void __iomem *devm_platform_ioremap_resource(struct platform_device *p, int i)
{
	(void)p; (void)i;
	return ERR_PTR(-ENODEV);
}
static inline const __be32 *of_get_address(void *np, int i, u64 *size, unsigned int *flags)
{
	(void)np; (void)i; (void)size; (void)flags;
	return NULL;
}

/* ---- regmap: an array of registers ---- */
enum regcache_type { REGCACHE_NONE, REGCACHE_MAPLE };
struct regmap_config {
	int reg_bits, reg_stride, val_bits;
	unsigned int max_register;
	bool (*precious_reg)(struct device *, unsigned int);
	bool (*volatile_reg)(struct device *, unsigned int);
	enum regcache_type cache_type;
};
struct regmap {
	u32 regs[16];
	unsigned int writes;
};
static inline u32 *bshim_reg(struct regmap *m, unsigned int reg)
{
	if (reg % 4 || reg / 4 >= 16)
		hegel_fail("regmap access to an unknown register");
	return &m->regs[reg / 4];
}
static inline int regmap_read(struct regmap *m, unsigned int reg, unsigned int *val)
{
	*val = *bshim_reg(m, reg);
	return 0;
}
static inline int regmap_write(struct regmap *m, unsigned int reg, unsigned int val)
{
	*bshim_reg(m, reg) = val;
	m->writes++;
	return 0;
}
static inline int regmap_update_bits(struct regmap *m, unsigned int reg, unsigned int mask,
				     unsigned int val)
{
	u32 *r = bshim_reg(m, reg);

	*r = (*r & ~mask) | (val & mask);
	m->writes++;
	return 0;
}
static inline struct regmap *devm_regmap_init_mmio(struct device *d, void __iomem *base,
						   const struct regmap_config *c)
{
	(void)d; (void)base; (void)c;
	return ERR_PTR(-ENODEV);
}

/* ---- clock: enable count must stay 0/1 ---- */
struct clk {
	int enabled;
	long rate;
	int set_rate_calls;
};
static inline int clk_prepare_enable(struct clk *c)
{
	if (c->enabled)
		hegel_fail("clk_prepare_enable on an already enabled clock (unbalanced)");
	c->enabled++;
	return 0;
}
static inline void clk_disable_unprepare(struct clk *c)
{
	if (!c->enabled)
		hegel_fail("clk_disable_unprepare on a disabled clock (unbalanced)");
	c->enabled--;
}
static inline int clk_set_rate(struct clk *c, unsigned long rate)
{
	c->rate = (long)rate;
	c->set_rate_calls++;
	return 0;
}
static inline struct clk *devm_clk_get(struct device *d, const char *id)
{
	(void)d; (void)id;
	return ERR_PTR(-ENODEV);
}

/* ---- PCM ---- */
#define SNDRV_PCM_STREAM_PLAYBACK 0
#define SNDRV_PCM_STREAM_CAPTURE 1
#define SNDRV_PCM_TRIGGER_STOP 0
#define SNDRV_PCM_TRIGGER_START 1
#define SNDRV_PCM_TRIGGER_PAUSE_PUSH 3
#define SNDRV_PCM_TRIGGER_PAUSE_RELEASE 4
#define SNDRV_PCM_TRIGGER_SUSPEND 5
#define SNDRV_PCM_TRIGGER_RESUME 6
#define SNDRV_PCM_RATE_CONTINUOUS (1U << 30)
#define SNDRV_PCM_FMTBIT_S16_LE (1ULL << 2)
#define SNDRV_PCM_FMTBIT_S24_LE (1ULL << 6)
#define SNDRV_PCM_FMTBIT_S32_LE (1ULL << 10)
struct snd_pcm_substream { int stream; };
/* params reduced to what the driver reads: sample width, rate, channels */
struct snd_pcm_hw_params {
	int width;
	unsigned int rate;
	unsigned int channels;
};
static inline int params_width(const struct snd_pcm_hw_params *p) { return p->width; }
static inline unsigned int params_rate(const struct snd_pcm_hw_params *p) { return p->rate; }
static inline unsigned int params_channels(const struct snd_pcm_hw_params *p) { return p->channels; }
/* soc-utils.c semantics: frame = width * channels; bclk = frame * rate */
static inline int snd_soc_params_to_frame_size(const struct snd_pcm_hw_params *p)
{
	return p->width * (int)p->channels;
}
static inline int snd_soc_params_to_bclk(const struct snd_pcm_hw_params *p)
{
	int f = snd_soc_params_to_frame_size(p);

	return f > 0 ? f * (int)p->rate : f;
}

/* ---- DMA engine PCM ---- */
#define DMA_SLAVE_BUSWIDTH_4_BYTES 4
#define SND_DMAENGINE_PCM_DAI_FLAG_PACK (1 << 0)
struct snd_dmaengine_dai_dma_data {
	dma_addr_t addr;
	int addr_width;
	u32 maxburst;
	unsigned int flags;
};
static inline int devm_snd_dmaengine_pcm_register(struct device *d, const void *c, unsigned int f)
{
	(void)d; (void)c; (void)f;
	return 0;
}

/* ---- ASoC DAI ---- */
#define SND_SOC_DAI_FORMAT_I2S 1
#define SND_SOC_DAI_FORMAT_RIGHT_J 2
#define SND_SOC_DAI_FORMAT_LEFT_J 3
#define SND_SOC_DAI_FORMAT_DSP_A 4
#define SND_SOC_DAI_FORMAT_DSP_B 5
#define SND_SOC_DAIFMT_I2S SND_SOC_DAI_FORMAT_I2S
#define SND_SOC_DAIFMT_RIGHT_J SND_SOC_DAI_FORMAT_RIGHT_J
#define SND_SOC_DAIFMT_LEFT_J SND_SOC_DAI_FORMAT_LEFT_J
#define SND_SOC_DAIFMT_DSP_A SND_SOC_DAI_FORMAT_DSP_A
#define SND_SOC_DAIFMT_DSP_B SND_SOC_DAI_FORMAT_DSP_B
#define SND_SOC_DAIFMT_CONT (1 << 4)
#define SND_SOC_DAIFMT_NB_NF (0 << 8)
#define SND_SOC_DAIFMT_NB_IF (2 << 8)
#define SND_SOC_DAIFMT_IB_NF (3 << 8)
#define SND_SOC_DAIFMT_IB_IF (4 << 8)
#define SND_SOC_DAIFMT_CBP_CFP (1 << 12)
#define SND_SOC_DAIFMT_CBC_CFP (2 << 12)
#define SND_SOC_DAIFMT_CBP_CFC (3 << 12)
#define SND_SOC_DAIFMT_CBC_CFC (4 << 12)
#define SND_SOC_DAIFMT_BP_FP SND_SOC_DAIFMT_CBP_CFP
#define SND_SOC_DAIFMT_BC_FP SND_SOC_DAIFMT_CBC_CFP
#define SND_SOC_DAIFMT_BP_FC SND_SOC_DAIFMT_CBP_CFC
#define SND_SOC_DAIFMT_BC_FC SND_SOC_DAIFMT_CBC_CFC
#define SND_SOC_DAIFMT_FORMAT_MASK 0x000f
#define SND_SOC_DAIFMT_INV_MASK 0x0f00
#define SND_SOC_DAIFMT_CLOCK_PROVIDER_MASK 0xf000
#define SND_SOC_POSSIBLE_DAIFMT_I2S (1 << SND_SOC_DAI_FORMAT_I2S)
#define SND_SOC_POSSIBLE_DAIFMT_RIGHT_J (1 << SND_SOC_DAI_FORMAT_RIGHT_J)
#define SND_SOC_POSSIBLE_DAIFMT_LEFT_J (1 << SND_SOC_DAI_FORMAT_LEFT_J)
#define SND_SOC_POSSIBLE_DAIFMT_DSP_A (1 << SND_SOC_DAI_FORMAT_DSP_A)
#define SND_SOC_POSSIBLE_DAIFMT_DSP_B (1 << SND_SOC_DAI_FORMAT_DSP_B)
#define SND_SOC_POSSIBLE_DAIFMT_INV_SHIFT 32
#define SND_SOC_POSSIBLE_DAIFMT_NB_NF (0x1ULL << SND_SOC_POSSIBLE_DAIFMT_INV_SHIFT)
#define SND_SOC_POSSIBLE_DAIFMT_NB_IF (0x2ULL << SND_SOC_POSSIBLE_DAIFMT_INV_SHIFT)
#define SND_SOC_POSSIBLE_DAIFMT_IB_NF (0x4ULL << SND_SOC_POSSIBLE_DAIFMT_INV_SHIFT)
#define SND_SOC_POSSIBLE_DAIFMT_IB_IF (0x8ULL << SND_SOC_POSSIBLE_DAIFMT_INV_SHIFT)

/* active = number of streams the ASoC core counts as running on the DAI */
struct snd_soc_dai {
	void *drvdata;
	unsigned int active;
};
static inline void *snd_soc_dai_get_drvdata(struct snd_soc_dai *d) { return d->drvdata; }
static inline unsigned int snd_soc_dai_active(struct snd_soc_dai *d) { return d->active; }
static inline void snd_soc_dai_init_dma_data(struct snd_soc_dai *d, void *p, void *c)
{
	(void)d; (void)p; (void)c;
}
struct snd_soc_dai_ops {
	int (*probe)(struct snd_soc_dai *);
	int (*startup)(struct snd_pcm_substream *, struct snd_soc_dai *);
	void (*shutdown)(struct snd_pcm_substream *, struct snd_soc_dai *);
	int (*prepare)(struct snd_pcm_substream *, struct snd_soc_dai *);
	int (*trigger)(struct snd_pcm_substream *, int, struct snd_soc_dai *);
	int (*hw_params)(struct snd_pcm_substream *, struct snd_pcm_hw_params *,
			 struct snd_soc_dai *);
	int (*set_fmt)(struct snd_soc_dai *, unsigned int);
	int (*set_bclk_ratio)(struct snd_soc_dai *, unsigned int);
	int (*set_tdm_slot)(struct snd_soc_dai *, unsigned int, unsigned int, int, int);
	const u64 *auto_selectable_formats;
	int num_auto_selectable_formats;
};
struct snd_soc_pcm_stream {
	unsigned int channels_min, channels_max;
	unsigned int rates, rate_min, rate_max;
	u64 formats;
};
struct snd_soc_dai_driver {
	const char *name;
	struct snd_soc_pcm_stream playback, capture;
	const struct snd_soc_dai_ops *ops;
	unsigned int symmetric_rate : 1;
	unsigned int symmetric_sample_bits : 1;
};
struct snd_soc_component_driver {
	const char *name;
	unsigned int legacy_dai_naming : 1;
};
static inline int devm_snd_soc_register_component(struct device *d,
						  const struct snd_soc_component_driver *c,
						  struct snd_soc_dai_driver *dd, int n)
{
	(void)d; (void)c; (void)dd; (void)n;
	return 0;
}

#endif /* BSHIM_H */
