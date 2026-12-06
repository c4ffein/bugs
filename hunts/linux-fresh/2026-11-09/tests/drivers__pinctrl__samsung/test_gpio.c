/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* pinctrl-samsung.c gpiolib callbacks (set / get / direction_input /
** direction_output / set_config) against a register model, on drawn bank
** geometries including two-register CON banks.
**
** Property (gpio_model): over a random sequence of gpiolib calls on random
** (bank, offset):
**  - set(v) makes the DAT bit v and get() returns it;
**  - direction_output(v) makes CON = output (1) and DAT = v;
**    direction_input makes CON = input (0), DAT unchanged;
**  - set_config(BIAS_DISABLE / PULL_DOWN / PULL_UP) writes pud_val[...]
**    into the pin's PUD field; any other parameter is -ENOTSUPP and
**    changes nothing;
**  - no call changes any other pin's fields or any other register;
**  - a failing clk_enable makes the call fail and change nothing;
**  - clocks always balance. */

#include "hegel_c.h"
#include "kshim.h"
#include "pinctrl-samsung.c"
#include "samsung_fixture.h"

static void
gpio_model (hegel_testcase *tc)
{
  struct fixture *fx = fixture_new (tc, hegel_draw_bool (tc));
  fx_randomize (tc, fx);
  u8 *shadow = hegel_alloc (tc, fx->mmio_size);
  memcpy (shadow, fx->mmio, fx->mmio_size);
  char buf[160];

  int steps = hegel_draw_int (tc, 1, 40);
  for (int s = 0; s < steps; s++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    unsigned b = (unsigned)hegel_draw_int (tc, 0, (int)fx->d.nr_banks - 1);
    struct samsung_pin_bank *bk = &fx->banks[b];
    unsigned off = (unsigned)hegel_draw_int (tc, 0, bk->nr_pins - 1);
    int op = hegel_draw_int (tc, 0, 4);
    int val = hegel_draw_bool (tc);
    int param = hegel_draw_int (tc, 0, 7);
    bool clkfail = hegel_draw_int (tc, 0, 15) == 0;
    hegel_stop_span (tc, 0);
    struct gpio_chip *gc = &bk->gpio_chip;

    /* expected effect, applied to a copy of the registers through the
    ** test's own field accessors */
    u8 *saved = fx->mmio;
    fx->mmio = shadow;
    int want = 0;
    if (clkfail && op != 4) {
      want = -EIO;
    } else {
      switch (op) {
      case 0:
        field_write (fx, bk, PINCFG_TYPE_DAT, off, (u32)val);
        break;
      case 2:
        field_write (fx, bk, PINCFG_TYPE_DAT, off, (u32)val);
        field_write (fx, bk, PINCFG_TYPE_FUNC, off, PIN_CON_FUNC_OUTPUT);
        break;
      case 3:
        field_write (fx, bk, PINCFG_TYPE_FUNC, off, PIN_CON_FUNC_INPUT);
        break;
      case 4:
        if (param == PIN_CONFIG_BIAS_DISABLE)
          want = PUD_PULL_DISABLE;
        else if (param == PIN_CONFIG_BIAS_PULL_DOWN)
          want = PUD_PULL_DOWN;
        else if (param == PIN_CONFIG_BIAS_PULL_UP)
          want = PUD_PULL_UP;
        else
          want = -1;
        if (want >= 0 && clkfail)
          want = -2;
        if (want >= 0)
          field_write (fx, bk, PINCFG_TYPE_PUD, off, fx->d.pud_val[want]);
        break;
      }
    }
    fx->mmio = saved;

    kshim_clk_fail = clkfail;
    int r = 0, got = -1;
    switch (op) {
    case 0:
      snprintf (buf, sizeof buf, "step %d: set %s-%u = %d", s, bk->name, off, val);
      r = samsung_gpio_set (gc, off, val);
      break;
    case 1:
      snprintf (buf, sizeof buf, "step %d: get %s-%u", s, bk->name, off);
      got = samsung_gpio_get (gc, off);
      break;
    case 2:
      snprintf (buf, sizeof buf, "step %d: output %s-%u = %d", s, bk->name, off, val);
      r = samsung_gpio_direction_output (gc, off, val);
      break;
    case 3:
      snprintf (buf, sizeof buf, "step %d: input %s-%u", s, bk->name, off);
      r = samsung_gpio_direction_input (gc, off);
      break;
    default:
      snprintf (buf, sizeof buf, "step %d: set_config %s-%u param %d", s, bk->name, off, param);
      r = samsung_gpio_set_config (gc, off,
                                   pinconf_to_config_packed ((enum pin_config_param)param, 1));
      break;
    }
    kshim_clk_fail = 0;
    hegel_note (tc, buf);

    if (op == 1) {
      if (clkfail) {
        HEGEL_ASSERT (got == -EIO, "step %d: get with failing clock = %d", s, got);
      } else {
        u8 *sv = fx->mmio;
        fx->mmio = shadow;
        u32 m = field_read (fx, bk, PINCFG_TYPE_DAT, off);
        fx->mmio = sv;
        HEGEL_ASSERT (got == (int)m, "step %d: get = %d, DAT bit is %u", s, got, m);
      }
    } else if (op == 4) {
      int exp = want == -1 ? -ENOTSUPP : want == -2 ? -EIO : 0;
      HEGEL_ASSERT (r == exp, "step %d: set_config returned %d, expected %d", s, r, exp);
    } else {
      HEGEL_ASSERT (r == want, "step %d: returned %d, expected %d", s, r, want);
    }
    HEGEL_ASSERT (kshim_clk_balance == 0, "step %d: clocks unbalanced (%ld)", s,
                  kshim_clk_balance);
    for (size_t i = 0; i + 4 <= fx->mmio_size; i += 4)
      HEGEL_ASSERT (*(u32 *)(fx->mmio + i) == *(u32 *)(shadow + i),
                    "step %d: register at 0x%03zx = %08x, model %08x (bank %s)", s, i,
                    *(u32 *)(fx->mmio + i), *(u32 *)(shadow + i),
                    fx->banks[i / FX_BANK_STRIDE].name);
  }
}

int
main (void)
{
  return hegel_run_test_result_n (gpio_model, 1500);
}
