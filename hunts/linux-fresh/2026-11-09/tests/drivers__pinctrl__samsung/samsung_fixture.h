/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* samsung_fixture.h — a drawn Samsung pin controller for tests that
** #include drivers/pinctrl/samsung/pinctrl-samsung.c.
**
** It builds what samsung_pinctrl_get_soc_data / samsung_pinctrl_register
** would build from SoC data (drvdata, banks with cumulative pin_base, one
** MMIO window), without DT.  Bank geometries are drawn under the
** convention every table in pinctrl-exynos*.c / pinctrl-s3c64xx.c follows
** and the driver itself relies on (pinmux_setup, set_direction, suspend):
**   - each non-CON field array fits in one 32-bit register;
**   - the CON (FUNC) array may span two consecutive registers (4-bit
**     fields with more than 8 pins, as s3c64xx's "4bit2" banks: gph, gpk,
**     gpl), the second at CON + 4;
**   - DAT is 1 bit per pin, PUD 2 bits, DRV 0/2/4 bits, CON_PDN/PUD_PDN 0/2.
** Registers are laid out CON [CON2] DAT PUD [DRV] [CON_PDN] [PUD_PDN], one
** bank every 0x40 bytes.
**
** field_read / field_write are the test's own oracle: they locate pin
** `off`'s field of type `t` in that layout. */

#ifndef SAMSUNG_FIXTURE_H
#define SAMSUNG_FIXTURE_H

#define FX_MAX_BANKS   6
#define FX_BANK_STRIDE 0x40

struct fixture {
  struct samsung_pinctrl_drv_data d;
  struct pinctrl_dev pctl;
  struct device dev;
  struct samsung_pin_bank banks[FX_MAX_BANKS];
  struct samsung_pin_bank_type types[FX_MAX_BANKS];
  u8 *mmio;
  size_t mmio_size;
  unsigned int group_pin;
  struct samsung_pin_group group;
  struct samsung_pmx_func func;
};

static const char *const fx_names[FX_MAX_BANKS] = { "gpa", "gpb", "gpc", "gpd", "gpe", "gpf" };

/* force_wide: make bank 0 a 4-bit CON bank with more than 8 pins. */
static struct fixture *
fixture_new (hegel_testcase *tc, bool force_wide)
{
  struct fixture *fx = hegel_alloc (tc, sizeof *fx);
  char buf[256];
  int n = 0;

  kshim_clk_balance = 0;
  kshim_clk_fail = 0;
  int nb = hegel_draw_int (tc, 1, FX_MAX_BANKS);
  fx->mmio_size = (size_t)nb * FX_BANK_STRIDE;
  fx->mmio = hegel_alloc (tc, fx->mmio_size);
  n += snprintf (buf + n, sizeof buf - n, "banks:");

  unsigned int pin_base = 0;
  for (int b = 0; b < nb; b++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    struct samsung_pin_bank_type *ty = &fx->types[b];
    bool wide = force_wide && b == 0;
    u8 wf = (wide || hegel_draw_bool (tc)) ? 4 : 2;
    int npins = wide ? hegel_draw_int (tc, 9, 16) : hegel_draw_int (tc, 1, 16);
    u8 drv = 0;
    int dsel = hegel_draw_int (tc, 0, 2);
    if (dsel == 2 && npins <= 8)
      drv = 4;
    else if (dsel >= 1)
      drv = 2;
    u8 pdn = hegel_draw_bool (tc) ? 2 : 0;
    u8 pudpdn = pdn && hegel_draw_bool (tc) ? 2 : 0;
    hegel_stop_span (tc, 0);

    u8 off = 0;
    ty->fld_width[PINCFG_TYPE_FUNC] = wf;
    ty->reg_offset[PINCFG_TYPE_FUNC] = off;
    off += (wf * npins > 32) ? 8 : 4;
    ty->fld_width[PINCFG_TYPE_DAT] = 1;
    ty->reg_offset[PINCFG_TYPE_DAT] = off; off += 4;
    ty->fld_width[PINCFG_TYPE_PUD] = 2;
    ty->reg_offset[PINCFG_TYPE_PUD] = off; off += 4;
    ty->fld_width[PINCFG_TYPE_DRV] = drv;
    if (drv) { ty->reg_offset[PINCFG_TYPE_DRV] = off; off += 4; }
    ty->fld_width[PINCFG_TYPE_CON_PDN] = pdn;
    if (pdn) { ty->reg_offset[PINCFG_TYPE_CON_PDN] = off; off += 4; }
    ty->fld_width[PINCFG_TYPE_PUD_PDN] = pudpdn;
    if (pudpdn) { ty->reg_offset[PINCFG_TYPE_PUD_PDN] = off; off += 4; }

    struct samsung_pin_bank *bk = &fx->banks[b];
    bk->type = ty;
    bk->pctl_base = fx->mmio;
    bk->pctl_offset = (u32)(b * FX_BANK_STRIDE);
    bk->nr_pins = (u8)npins;
    bk->name = fx_names[b];
    bk->id = (u32)b;
    bk->pin_base = pin_base;
    bk->drvdata = &fx->d;
    bk->gpio_chip.data = bk;          /* devm_gpiochip_add_data(.., bank) */
    bk->gpio_chip.ngpio = (u16)npins;
    pin_base += (unsigned)npins;
    if (n < (int)sizeof buf - 40)
      n += snprintf (buf + n, sizeof buf - n, " %s[%d pins, con %u-bit, drv %u, pdn %u]",
                     bk->name, npins, wf, drv, pdn);
  }
  hegel_note (tc, buf);

  fx->d.pin_banks = fx->banks;
  fx->d.nr_banks = (unsigned)nb;
  fx->d.nr_pins = pin_base;
  fx->d.virt_base = fx->mmio;
  fx->d.dev = &fx->dev;
  fx->d.pclk = NULL;
  fx->dev.driver_data = &fx->d;
  fx->pctl.driver_data = &fx->d;
  fx->pctl.dev = &fx->dev;
  fx->d.pctl_dev = &fx->pctl;
  fx->d.pin_groups = &fx->group;
  fx->d.nr_groups = 1;
  fx->d.pmx_functions = &fx->func;
  fx->d.nr_functions = 1;
  samsung_pud_value_init (&fx->d);
  return fx;
}

static struct samsung_pin_bank *
fx_bank_of (struct fixture *fx, unsigned int pin, unsigned int *off)
{
  for (unsigned b = 0; b < fx->d.nr_banks; b++) {
    struct samsung_pin_bank *bk = &fx->banks[b];
    if (pin >= bk->pin_base && pin < bk->pin_base + bk->nr_pins) {
      *off = pin - bk->pin_base;
      return bk;
    }
  }
  return NULL;
}

static volatile u32 *
fx_field_reg (struct fixture *fx, struct samsung_pin_bank *bk, int t, unsigned off,
              unsigned *shift)
{
  unsigned w = bk->type->fld_width[t];
  unsigned bit = off * w;
  *shift = bit % 32;
  return (volatile u32 *)(fx->mmio + bk->pctl_offset + bk->type->reg_offset[t]
                          + 4 * (bit / 32));
}

static u32
field_read (struct fixture *fx, struct samsung_pin_bank *bk, int t, unsigned off)
{
  unsigned shift, w = bk->type->fld_width[t];
  volatile u32 *r = fx_field_reg (fx, bk, t, off, &shift);
  return (*r >> shift) & ((1u << w) - 1);
}

static void
field_write (struct fixture *fx, struct samsung_pin_bank *bk, int t, unsigned off, u32 v)
{
  unsigned shift, w = bk->type->fld_width[t];
  volatile u32 *r = fx_field_reg (fx, bk, t, off, &shift);
  u32 m = ((1u << w) - 1) << shift;
  *r = (*r & ~m) | ((v << shift) & m);
}

/* Random register contents for every bank (all types). */
static void
fx_randomize (hegel_testcase *tc, struct fixture *fx)
{
  for (size_t i = 0; i + 4 <= fx->mmio_size; i += 4)
    *(u32 *)(fx->mmio + i) = (u32)hegel_draw_u64 (tc, 0, UINT32_MAX);
}

#endif /* SAMSUNG_FIXTURE_H */
