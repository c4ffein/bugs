/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* pinctrl-samsung.c: samsung_pinconf_set / _get / _group_set against a
** model of every (pin, config type) field, on drawn bank geometries.
**
** Properties:
**  1. pinconf_model — a random sequence of set (one or several configs at
**     once), group_set and get on DAT / PUD / DRV / CON_PDN / PUD_PDN with
**     in-range values: every get returns the model's value, every register
**     field of every pin equals the model after each step, configs of a type
**     the bank lacks (width 0) or an unknown type fail with -EINVAL and
**     change nothing, a failing clk_enable fails the call and changes
**     nothing, clocks always balance, and the pin -> bank lookup
**     (pin_to_reg_bank) picks the bank holding the pin.
**  2. pinconf_value_isolation — a value wider than the field (the DT
**     properties samsung,pin-pud / -drv / -con-pdn / -pud-pdn / -val are
**     packed as 8 bits with no range check) must not change any OTHER pin's
**     field: either the call fails or only the target field moves.  See the
**     wiki suspect: samsung_pinconf_rw ORs cfg_value << shift unmasked. */

#include "hegel_c.h"
#include "kshim.h"
#include "pinctrl-samsung.c"
#include "samsung_fixture.h"

static const int cfg_types[] = { PINCFG_TYPE_DAT, PINCFG_TYPE_PUD, PINCFG_TYPE_DRV,
                                 PINCFG_TYPE_CON_PDN, PINCFG_TYPE_PUD_PDN };

/* model[pin][type] */
static u32 (*model)[PINCFG_TYPE_NUM];

static void
load_model (struct fixture *fx)
{
  for (unsigned p = 0; p < fx->d.nr_pins; p++) {
    unsigned o;
    struct samsung_pin_bank *bk = fx_bank_of (fx, p, &o);
    for (int t = 0; t < PINCFG_TYPE_NUM; t++)
      model[p][t] = bk->type->fld_width[t] ? field_read (fx, bk, t, o) : 0;
  }
}

static void
check_model (hegel_testcase *tc, struct fixture *fx, int step)
{
  for (unsigned p = 0; p < fx->d.nr_pins; p++) {
    unsigned o;
    struct samsung_pin_bank *bk = fx_bank_of (fx, p, &o);
    for (int t = 0; t < PINCFG_TYPE_NUM; t++)
      if (bk->type->fld_width[t])
        HEGEL_ASSERT (field_read (fx, bk, t, o) == model[p][t],
                      "step %d: pin %u (%s-%u) type %d field %u, model %u", step, p,
                      bk->name, o, t, field_read (fx, bk, t, o), model[p][t]);
  }
  HEGEL_ASSERT (kshim_clk_balance == 0, "step %d: clocks unbalanced (%ld)", step,
                kshim_clk_balance);
}

static void
pinconf_model (hegel_testcase *tc)
{
  struct fixture *fx = fixture_new (tc, false);
  fx_randomize (tc, fx);
  model = hegel_alloc (tc, fx->d.nr_pins * sizeof *model);
  load_model (fx);
  char buf[160];

  int steps = hegel_draw_int (tc, 1, 30);
  for (int s = 0; s < steps; s++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    unsigned pin = (unsigned)hegel_draw_int (tc, 0, (int)fx->d.nr_pins - 1);
    int op = hegel_draw_int (tc, 0, 4);
    unsigned ncfg = (unsigned)hegel_draw_int (tc, 1, 3);
    unsigned long cfgs[3];
    int types[3];
    for (unsigned i = 0; i < ncfg; i++) {
      types[i] = hegel_draw_int (tc, 0, 15) == 0 ? hegel_draw_int (tc, PINCFG_TYPE_NUM, 255)
                 : cfg_types[hegel_draw_int (tc, 0, 4)];
      cfgs[i] = 0;
    }
    bool clkfail = hegel_draw_int (tc, 0, 15) == 0;
    hegel_stop_span (tc, 0);

    unsigned off;
    struct samsung_pin_bank *bk = fx_bank_of (fx, pin, &off);

    /* pin_to_reg_bank picks the right bank */
    void __iomem *reg;
    u32 roff;
    struct samsung_pin_bank *got;
    pin_to_reg_bank (&fx->d, pin, &reg, &roff, &got);
    HEGEL_ASSERT (got == bk && roff == off && reg == fx->mmio + bk->pctl_offset,
                  "pin_to_reg_bank(%u) -> bank %s off %u, expected %s off %u", pin,
                  got->name, roff, bk->name, off);

    /* values: in range for the target field */
    for (unsigned i = 0; i < ncfg; i++) {
      u32 w = types[i] < PINCFG_TYPE_NUM ? bk->type->fld_width[types[i]] : 0;
      u32 v = w ? (u32)hegel_draw_int (tc, 0, (1 << w) - 1) : (u32)hegel_draw_int (tc, 0, 3);
      cfgs[i] = PINCFG_PACK ((unsigned long)types[i], (unsigned long)v);
    }

    kshim_clk_fail = clkfail;
    if (op <= 2) {
      snprintf (buf, sizeof buf, "step %d: set pin %u (%s-%u) %u configs%s", s, pin,
                bk->name, off, ncfg, clkfail ? " (clk fails)" : "");
      hegel_note (tc, buf);
      int r = samsung_pinconf_set (&fx->pctl, pin, cfgs, ncfg);
      int want = 0;
      /* applied in order until the first failure */
      for (unsigned i = 0; i < ncfg; i++) {
        int t = types[i];
        if (t >= PINCFG_TYPE_NUM || !bk->type->fld_width[t]) { want = -EINVAL; break; }
        if (clkfail) { want = -EIO; break; }
        model[pin][t] = (u32)PINCFG_UNPACK_VALUE (cfgs[i]);
      }
      HEGEL_ASSERT (r == want, "step %d: pinconf_set returned %d, expected %d", s, r, want);
    } else if (op == 3) {
      /* group set on a one-pin group (the driver makes one group per pin) */
      fx->group_pin = pin;
      fx->group.pins = &fx->group_pin;
      fx->group.num_pins = 1;
      snprintf (buf, sizeof buf, "step %d: group_set pin %u %u configs", s, pin, ncfg);
      hegel_note (tc, buf);
      int r = samsung_pinconf_group_set (&fx->pctl, 0, cfgs, ncfg);
      HEGEL_ASSERT (r == 0, "group_set returned %d", r);
      for (unsigned i = 0; i < ncfg; i++) {
        int t = types[i];
        if (t >= PINCFG_TYPE_NUM || !bk->type->fld_width[t] || clkfail)
          break;
        model[pin][t] = (u32)PINCFG_UNPACK_VALUE (cfgs[i]);
      }
    } else {
      int t = types[0];
      unsigned long c = PINCFG_PACK ((unsigned long)t, 0UL);
      int r = samsung_pinconf_get (&fx->pctl, pin, &c);
      if (t >= PINCFG_TYPE_NUM || !bk->type->fld_width[t])
        HEGEL_ASSERT (r == -EINVAL, "step %d: get of absent type %d returned %d", s, t, r);
      else if (clkfail)
        HEGEL_ASSERT (r == -EIO, "step %d: get with failing clock returned %d", s, r);
      else
        HEGEL_ASSERT (r == 0 && PINCFG_UNPACK_VALUE (c) == model[pin][t],
                      "step %d: get pin %u type %d = %lu (r=%d), model %u", s, pin, t,
                      (unsigned long)PINCFG_UNPACK_VALUE (c), r, model[pin][t]);
    }
    kshim_clk_fail = 0;
    check_model (tc, fx, s);
  }
}

static void
pinconf_value_isolation (hegel_testcase *tc)
{
  struct fixture *fx = fixture_new (tc, false);
  fx_randomize (tc, fx);
  model = hegel_alloc (tc, fx->d.nr_pins * sizeof *model);
  load_model (fx);
  unsigned pin = (unsigned)hegel_draw_int (tc, 0, (int)fx->d.nr_pins - 1);
  unsigned off;
  struct samsung_pin_bank *bk = fx_bank_of (fx, pin, &off);
  int t = cfg_types[hegel_draw_int (tc, 0, 4)];
  hegel_assume (tc, bk->type->fld_width[t] != 0);
  u32 v = (u32)hegel_draw_int (tc, 0, 255);           /* any 8-bit DT value */
  char buf[128];
  snprintf (buf, sizeof buf, "pin %u (%s-%u of %u), type %d (%u-bit), value %u", pin,
            bk->name, off, bk->nr_pins, t, bk->type->fld_width[t], v);
  hegel_note (tc, buf);

  unsigned long c = PINCFG_PACK ((unsigned long)t, (unsigned long)v);
  int r = samsung_pinconf_set (&fx->pctl, pin, &c, 1);
  if (r != 0)
    return;                            /* rejecting is fine */
  for (unsigned p = 0; p < fx->d.nr_pins; p++) {
    if (p == pin)
      continue;
    unsigned o;
    struct samsung_pin_bank *b2 = fx_bank_of (fx, p, &o);
    for (int tt = 0; tt < PINCFG_TYPE_NUM; tt++)
      if (b2->type->fld_width[tt])
        HEGEL_ASSERT (field_read (fx, b2, tt, o) == model[p][tt],
                      "setting type %d = %u on pin %u (%u-bit field) changed pin %u (%s-%u) "
                      "type %d: %u -> %u", t, v, pin, bk->type->fld_width[t], p, b2->name, o,
                      tt, model[p][tt], field_read (fx, b2, tt, o));
  }
}

int
main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (pinconf_model, 1000);
  rc |= hegel_run_test_result_n (pinconf_value_isolation, 1000);
  return rc;
}
