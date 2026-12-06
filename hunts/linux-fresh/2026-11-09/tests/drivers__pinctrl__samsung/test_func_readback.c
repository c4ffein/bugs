/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* pinctrl-samsung.c: the pin function (CON field) written through the
** pinmux / gpiolib paths reads back through pinconf.
**
** samsung_pinmux_setup and samsung_gpio_set_direction both handle banks
** whose CON array spans two registers (shift >= 32 -> next register);
** samsung_pinconf_rw does not.  samsung_pin_dbg_show (debugfs "pins")
** calls samsung_pinconf_get for every config type, CON included, so on a
** 4-bit CON bank with more than 8 pins (s3c64xx gph/gpk/gpl) it shifts a
** u32 by 32..60 (undefined; UBSan reports it) and reports a field of the
** first CON register instead.
**
** Properties:
**  1. mux_then_get — after pinmux_setup(func f on pin p), pinconf_get
**     (FUNC) on p returns f; the test's own register decoder agrees; no
**     other pin's CON field changed; clocks balance.
**  2. gpio_dir_then_get — after gpio direction_output / direction_input
**     on (bank, offset), pinconf_get(FUNC) returns 1 / 0.
**  3. mux_then_get_narrow — property 1 restricted to geometries without a
**     second CON register: separates the suspected bug from any other. */

#include "hegel_c.h"
#include "kshim.h"
#include "pinctrl-samsung.c"
#include "samsung_fixture.h"

static void
check_func (hegel_testcase *tc, struct fixture *fx, unsigned pin, u32 want, const char *how)
{
  unsigned off;
  struct samsung_pin_bank *bk = fx_bank_of (fx, pin, &off);
  char buf[160];
  snprintf (buf, sizeof buf, "%s: pin %u = %s-%u, CON %u-bit x %u pins, expect func %u",
            how, pin, bk->name, off, bk->type->fld_width[PINCFG_TYPE_FUNC], bk->nr_pins, want);
  hegel_note (tc, buf);

  HEGEL_ASSERT (field_read (fx, bk, PINCFG_TYPE_FUNC, off) == want,
                "%s: register holds %u for pin %u, wrote %u", how,
                field_read (fx, bk, PINCFG_TYPE_FUNC, off), pin, want);
  unsigned long config = PINCFG_PACK (PINCFG_TYPE_FUNC, 0);
  int r = samsung_pinconf_get (&fx->pctl, pin, &config);
  HEGEL_ASSERT (r == 0, "pinconf_get(FUNC) returned %d", r);
  HEGEL_ASSERT (PINCFG_UNPACK_TYPE (config) == PINCFG_TYPE_FUNC, "type changed");
  HEGEL_ASSERT (PINCFG_UNPACK_VALUE (config) == want,
                "%s: pinconf_get(FUNC) on %s-%u (CON %u-bit, %u pins) = %lu, register field = %u",
                how, bk->name, off, bk->type->fld_width[PINCFG_TYPE_FUNC], bk->nr_pins,
                (unsigned long)PINCFG_UNPACK_VALUE (config), want);
  HEGEL_ASSERT (kshim_clk_balance == 0, "clock enable/disable unbalanced: %ld",
                kshim_clk_balance);
}

static void
mux_then_get_common (hegel_testcase *tc, bool allow_wide)
{
  struct fixture *fx = fixture_new (tc, allow_wide && hegel_draw_bool (tc));
  if (!allow_wide)
    for (unsigned b = 0; b < fx->d.nr_banks; b++)
      hegel_assume (tc, fx->banks[b].type->fld_width[PINCFG_TYPE_FUNC]
                        * fx->banks[b].nr_pins <= 32);
  fx_randomize (tc, fx);
  unsigned pin = (unsigned)hegel_draw_int (tc, 0, (int)fx->d.nr_pins - 1);
  unsigned off;
  struct samsung_pin_bank *bk = fx_bank_of (fx, pin, &off);
  u32 f = (u32)hegel_draw_int (tc, 0, (1 << bk->type->fld_width[PINCFG_TYPE_FUNC]) - 1);

  /* Snapshot every other pin's CON field. */
  u32 *before = hegel_alloc (tc, fx->d.nr_pins * sizeof *before);
  for (unsigned p = 0; p < fx->d.nr_pins; p++) {
    unsigned o;
    struct samsung_pin_bank *b2 = fx_bank_of (fx, p, &o);
    before[p] = field_read (fx, b2, PINCFG_TYPE_FUNC, o);
  }

  fx->group_pin = pin;
  fx->group.name = "grp";
  fx->group.pins = &fx->group_pin;
  fx->group.num_pins = 1;
  fx->func.name = "fn";
  fx->func.val = f;
  int r = samsung_pinmux_set_mux (&fx->pctl, 0, 0);
  HEGEL_ASSERT (r == 0, "set_mux returned %d", r);

  for (unsigned p = 0; p < fx->d.nr_pins; p++) {
    if (p == pin)
      continue;
    unsigned o;
    struct samsung_pin_bank *b2 = fx_bank_of (fx, p, &o);
    HEGEL_ASSERT (field_read (fx, b2, PINCFG_TYPE_FUNC, o) == before[p],
                  "set_mux on pin %u changed pin %u's function", pin, p);
  }
  check_func (tc, fx, pin, f, "pinmux");
}

static void
mux_then_get (hegel_testcase *tc)
{
  mux_then_get_common (tc, true);
}

static void
mux_then_get_narrow (hegel_testcase *tc)
{
  mux_then_get_common (tc, false);
}

static void
gpio_dir_then_get (hegel_testcase *tc)
{
  struct fixture *fx = fixture_new (tc, hegel_draw_bool (tc));
  fx_randomize (tc, fx);
  unsigned b = (unsigned)hegel_draw_int (tc, 0, (int)fx->d.nr_banks - 1);
  struct samsung_pin_bank *bk = &fx->banks[b];
  unsigned off = (unsigned)hegel_draw_int (tc, 0, bk->nr_pins - 1);
  bool out = hegel_draw_bool (tc);
  int val = hegel_draw_bool (tc);

  int r = out ? samsung_gpio_direction_output (&bk->gpio_chip, off, val)
              : samsung_gpio_direction_input (&bk->gpio_chip, off);
  HEGEL_ASSERT (r == 0, "direction returned %d", r);
  check_func (tc, fx, bk->pin_base + off, out ? PIN_CON_FUNC_OUTPUT : PIN_CON_FUNC_INPUT,
              out ? "direction_output" : "direction_input");
}

int
main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (mux_then_get_narrow, 1000);
  rc |= hegel_run_test_result_n (mux_then_get, 1000);
  rc |= hegel_run_test_result_n (gpio_dir_then_get, 1000);
  return rc;
}
