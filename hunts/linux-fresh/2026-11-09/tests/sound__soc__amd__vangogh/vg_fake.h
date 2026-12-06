/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Test helpers for the vangogh (ACP 5.x) tests.  Include after the
** driver's .c (acp5x-i2s.c or acp5x-pcm-dma.c): they use its types.
**
** The fake MMIO window is exactly the resource pci-acp5x.c hands the DMA
** platform device (res[0]: ACP5x_REG_START .. ACP5x_REG_END inclusive),
** so ASan reports any register access the mapping does not cover.
** Register numbers are the absolute ACP addresses (acp_readl subtracts
** ACP5x_PHY_BASE_ADDRESS). */
#ifndef VG_FAKE_H
#define VG_FAKE_H

#include "hegel_c.h"

#define VG_MMIO_SIZE ((size_t) (ACP5x_REG_END - ACP5x_REG_START) + 1)

static void *vg_mmio_open (void)
{
  memset (&acp_mmio, 0, sizeof acp_mmio);
  acp_mmio.mem = calloc (1, VG_MMIO_SIZE);
  acp_mmio.size = VG_MMIO_SIZE;
  if (!acp_mmio.mem)
    hegel_health_fail ("calloc of the fake ACP MMIO window failed");
  return acp_mmio.mem;          /* what devm_ioremap(res[0]) gives the driver */
}

static void vg_mmio_close (void)
{
  free (acp_mmio.mem);
  memset (&acp_mmio, 0, sizeof acp_mmio);
}

static int vg_reg_in_window (u32 reg)
{
  return reg >= ACP5x_PHY_BASE_ADDRESS && reg - ACP5x_PHY_BASE_ADDRESS + 4 <= VG_MMIO_SIZE;
}

static u32 vg_reg (u32 reg)
{
  u32 v = 0;
  if (vg_reg_in_window (reg))
    memcpy (&v, acp_mmio.mem + (reg - ACP5x_PHY_BASE_ADDRESS), 4);
  return v;
}

static void vg_set_reg (u32 reg, u32 v)
{
  if (vg_reg_in_window (reg))
    memcpy (acp_mmio.mem + (reg - ACP5x_PHY_BASE_ADDRESS), &v, 4);
}

/* hw_params with one format, one rate and one buffer size */
static void vg_params (struct snd_pcm_hw_params *p, int fmt, unsigned int rate,
                       unsigned int buffer_bytes)
{
  struct snd_mask *m;
  memset (p, 0, sizeof *p);
  m = &p->masks[SNDRV_PCM_HW_PARAM_FORMAT - SNDRV_PCM_HW_PARAM_FIRST_MASK];
  m->bits[fmt / 32] |= 1u << (fmt % 32);
  p->intervals[SNDRV_PCM_HW_PARAM_RATE - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL].min = rate;
  p->intervals[SNDRV_PCM_HW_PARAM_RATE - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL].max = rate;
  p->intervals[SNDRV_PCM_HW_PARAM_BUFFER_BYTES - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL].min =
    buffer_bytes;
  p->intervals[SNDRV_PCM_HW_PARAM_BUFFER_BYTES - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL].max =
    buffer_bytes;
}

/* bits per sample of the formats the driver handles */
static unsigned int vg_format_bits (int fmt)
{
  switch (fmt) {
  case SNDRV_PCM_FORMAT_S8: case SNDRV_PCM_FORMAT_U8: return 8;
  case SNDRV_PCM_FORMAT_S16_LE: return 16;
  case SNDRV_PCM_FORMAT_S24_LE: case SNDRV_PCM_FORMAT_S32_LE: return 32;
  default: return 16;
  }
}

/* the rates SNDRV_PCM_RATE_* bits stand for (index = bit) */
static const unsigned int vg_rate_of_bit[] = {
  5512, 8000, 11025, 16000, 22050, 32000, 44100, 48000, 64000, 88200, 96000, 176400, 192000,
  352800, 384000, 705600, 768000, 12000, 24000, 128000,
};
#define VG_N_RATE_BITS ((int) (sizeof vg_rate_of_bit / sizeof vg_rate_of_bit[0]))

#endif
