/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shared harness for sound/spi/at73c213.c: the fake world (shim/at73_world.h),
** the driver itself (included from the kernel checkout, so its static
** functions are reachable), and generators. */
#ifndef AT73_HARNESS_H
#define AT73_HARNESS_H

#include "hegel_c.h"
#include "at73_world.h"
#include AT73_SRC

#define AT73_NCTL  ((int) ARRAY_SIZE (snd_at73c213_controls))
#define AT73_NREGS 18

enum { AT73_STEREO, AT73_MONO, AT73_SWITCH };

/* What a control's put may touch: per register, the bits of its field,
** decoded from private_value the way the get/put callbacks decode it. */
struct at73_field {
  int kind;
  int nregs;
  int reg[2];
  unsigned int bits[2];
  int mask;
};

static void at73_field_of (const struct snd_kcontrol_new *n, struct at73_field *f)
{
  unsigned long pv = n->private_value;
  memset (f, 0, sizeof *f);
  if (n->get == snd_at73c213_stereo_get) {
    f->kind = AT73_STEREO;
    f->mask = (int) ((pv >> 24) & 0xff);
    f->nregs = 2;
    f->reg[0] = (int) (pv & 0xff);
    f->reg[1] = (int) ((pv >> 8) & 0xff);
    f->bits[0] = (unsigned int) f->mask << ((pv >> 16) & 0x07);
    f->bits[1] = (unsigned int) f->mask << ((pv >> 19) & 0x07);
  } else {
    int shift = (int) ((pv >> 8) & 0xff);
    f->kind = (n->get == snd_at73c213_mono_get) ? AT73_MONO : AT73_SWITCH;
    f->mask = (int) ((pv >> 16) & 0xff);
    f->nregs = 1;
    f->reg[0] = (int) (pv & 0xff);
    f->bits[0] = (unsigned int) f->mask << shift;
  }
}

/* The register image the driver leaves after a successful chip init
** (snd_at73c213_chip_init's writes, in order, on top of the reset image). */
static void at73_post_init_image (u8 *img)
{
  memcpy (img, snd_at73c213_original_image, AT73_NREGS);
  img[DAC_RST] = 0x03;
  img[DAC_PRECH] = 1 << DAC_PRECH_ONMSTR;
  img[PA_CTRL] = (1 << PA_CTRL_APALP) | 0x0f;
  img[DAC_CTRL] = (1 << DAC_CTRL_ONDACL) | (1 << DAC_CTRL_ONDACR)
                  | (1 << DAC_CTRL_ONLNOL) | (1 << DAC_CTRL_ONLNOR);
  img[DAC_LMPG] = img[DAC_RMPG] = img[DAC_LLOG] = img[DAC_RLOG] = 0x3f;
  img[DAC_LLIG] = img[DAC_RLIG] = img[DAC_AUXG] = 0x11;
}

enum { AT73_IMG_RESET, AT73_IMG_POST_INIT, AT73_IMG_RANDOM };

/* A chip for the mixer callbacks: register image (reset / post-init /
** arbitrary bytes, or `which` forced when >= 0), the fake DAC holding the
** same bytes, and one kcontrol per entry of snd_at73c213_controls. */
static struct snd_at73c213 *at73_mixer_chip (hegel_testcase *tc, struct snd_kcontrol *kctl,
                                             int which)
{
  struct snd_at73c213 *chip = hegel_alloc (tc, sizeof *chip);
  struct spi_device *spi = hegel_alloc (tc, sizeof *spi);
  int i;

  chip->spi = spi;
  if (which < 0)
    which = hegel_draw_int (tc, AT73_IMG_RESET, AT73_IMG_RANDOM);
  if (which == AT73_IMG_RESET)
    memcpy (chip->reg_image, snd_at73c213_original_image, AT73_NREGS);
  else if (which == AT73_IMG_POST_INIT)
    at73_post_init_image (chip->reg_image);
  else
    hegel_draw_bytes (tc, AT73_NREGS, AT73_NREGS, chip->reg_image, AT73_NREGS);
  memcpy (at73w.dac_regs, chip->reg_image, AT73_NREGS);

  for (i = 0; i < AT73_NCTL; i++) {
    memset (&kctl[i], 0, sizeof kctl[i]);
    kctl[i].tmpl = &snd_at73c213_controls[i];
    kctl[i].private_value = snd_at73c213_controls[i].private_value;
    kctl[i].private_data = chip;
  }
  return chip;
}

static void at73_note_image (hegel_testcase *tc, const char *what, const u8 *img)
{
  char buf[160];
  int n = snprintf (buf, sizeof buf, "%s:", what), i;
  for (i = 0; i < AT73_NREGS && n < (int) sizeof buf - 4; i++)
    n += snprintf (buf + n, sizeof buf - n, " %02x", img[i]);
  hegel_note (tc, buf);
}

/* A board and an SPI device the probe can take. */
static void at73_probe_setup (hegel_testcase *tc, struct spi_device *spi,
                              struct at73c213_board_info *board)
{
  memset (spi, 0, sizeof *spi);
  memset (board, 0, sizeof *board);
  board->ssc_id = hegel_draw_int (tc, 0, 3);
  board->dac_clk = &at73w.dac_clk;
  hegel_draw_regex (tc, "[A-Za-z0-9 _-]{0,31}", board->shortname, (int) sizeof board->shortname);
  spi->dev.platform_data = board;
  /* SSC clocks on the boards this DAC sits on are the peripheral bus clock */
  at73w.ssc_clk.rate = hegel_draw_u64 (tc, 20000000UL, 200000000UL);
  at73w.dac_clk.round_mode = AT73_ROUND_EXACT;
}

#endif /* AT73_HARNESS_H */
