/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
 * i2s_harness.h — compiles sound/soc/bcm/bcm2835-i2s.c from the checkout
 * (#include, so its static DAI ops are reachable) against shim/bshim.h, and
 * builds a probed-looking device by hand (probe itself needs MMIO + DT).
 */
#ifndef I2S_HARNESS_H
#define I2S_HARNESS_H

#include <bshim.h>
#include <sound/soc/bcm/bcm2835-i2s.c>

struct i2s_rig {
	struct bcm2835_i2s_dev dev;
	struct device device;
	struct regmap map;
	struct clk clk;
	struct snd_soc_dai dai;
};

static void rig_init(struct i2s_rig *r)
{
	memset(r, 0, sizeof(*r));
	r->dev.dev = &r->device;
	r->dev.i2s_regmap = &r->map;
	r->dev.clk = &r->clk;
	r->dai.drvdata = &r->dev;
	bshim_dev_warns = 0;
	bshim_dev_errs = 0;
}

static const unsigned int rig_formats[] = {
	SND_SOC_DAIFMT_I2S, SND_SOC_DAIFMT_RIGHT_J, SND_SOC_DAIFMT_LEFT_J,
	SND_SOC_DAIFMT_DSP_A, SND_SOC_DAIFMT_DSP_B,
};
static const unsigned int rig_invs[] = {
	SND_SOC_DAIFMT_NB_NF, SND_SOC_DAIFMT_NB_IF, SND_SOC_DAIFMT_IB_NF, SND_SOC_DAIFMT_IB_IF,
};
static const unsigned int rig_providers[] = {
	SND_SOC_DAIFMT_BP_FP, SND_SOC_DAIFMT_BC_FP, SND_SOC_DAIFMT_BP_FC, SND_SOC_DAIFMT_BC_FC,
};

/* A fmt word the driver advertises (bcm2835_selectable_formats), +/- CONT. */
static unsigned int rig_draw_fmt(hegel_testcase *tc)
{
	unsigned int fmt = rig_formats[hegel_draw_int(tc, 0, 4)] |
			   rig_invs[hegel_draw_int(tc, 0, 3)] |
			   rig_providers[hegel_draw_int(tc, 0, 3)];

	if (hegel_draw_bool(tc))
		fmt |= SND_SOC_DAIFMT_CONT;
	return fmt;
}

static bool rig_bit_clock_provider(unsigned int fmt)
{
	unsigned int p = fmt & SND_SOC_DAIFMT_CLOCK_PROVIDER_MASK;

	return p == SND_SOC_DAIFMT_BP_FP || p == SND_SOC_DAIFMT_BP_FC;
}
static bool rig_frame_provider(unsigned int fmt)
{
	unsigned int p = fmt & SND_SOC_DAIFMT_CLOCK_PROVIDER_MASK;

	return p == SND_SOC_DAIFMT_BP_FP || p == SND_SOC_DAIFMT_BC_FP;
}

#endif /* I2S_HARNESS_H */
