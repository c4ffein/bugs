/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Model test of the pinconf side: a random sequence of pin_config_set,
** pin_config_group_set, pin_config_get and pin_config_group_get calls
** (any pin number 0..63, so unregistered pins too; config lists mixing
** supported, unsupported and arbitrary packed configs) against a model of
** the whole register file.  After every call:
**   - the return code matches the model (first failing config's error,
**     -EINVAL for an unregistered pin, 0 otherwise);
**   - the register file equals the model bit for bit: a call that fails
**     writes nothing for that pin, and a successful one changes exactly the
**     target pin's conf nibble (no neighbour, other port or mux register);
**   - get returns what the model's nibble says. */
#include "ur_harness.h"

static u32 model[UR_MMIO_BYTES / 4];

static int model_pin_set (unsigned int pin, const unsigned long *cfgs, unsigned int n)
{
  if (pin >= UR_NPINS)
    return -EINVAL;
  u32 nib = ur_conf_nibble (model, pin);
  for (unsigned int i = 0; i < n; i++) {
    int r = ur_model_apply (cfgs[i], &nib);
    if (r)
      return r;
  }
  ur_set_conf_nibble (model, pin, nib);
  return 0;
}

static int model_pin_get (unsigned int pin, unsigned long *cfg)
{
  if (pin >= UR_NPINS)
    return -EINVAL;
  u32 nib = ur_conf_nibble (model, pin);
  u32 pull = (nib >> 2) & 3u, drive = nib & 3u;
  enum pin_config_param p = pinconf_to_config_param (*cfg);
  switch (p) {
  case PIN_CONFIG_BIAS_DISABLE:
  case PIN_CONFIG_BIAS_HIGH_IMPEDANCE:
    if (pull != 0) return -EINVAL;
    *cfg = pinconf_to_config_packed (p, 1); return 0;
  case PIN_CONFIG_BIAS_PULL_UP:
    if (pull != 1) return -EINVAL;
    *cfg = pinconf_to_config_packed (p, 1); return 0;
  case PIN_CONFIG_BIAS_PULL_DOWN:
  case PIN_CONFIG_BIAS_PULL_PIN_DEFAULT:
    if (pull != 2) return -EINVAL;
    *cfg = pinconf_to_config_packed (p, 1); return 0;
  case PIN_CONFIG_DRIVE_STRENGTH:
    *cfg = pinconf_to_config_packed (p, ur_strengths[drive]); return 0;
  default:
    return -EINVAL;
  }
}

static unsigned int draw_pin (hegel_testcase *tc)
{
  /* mostly registered pins, sometimes one past the table or beyond */
  return hegel_draw_int (tc, 0, 9) ? (unsigned int) hegel_draw_int (tc, 0, UR_NPINS - 1)
                                   : (unsigned int) hegel_draw_int (tc, UR_NPINS, 63);
}

static void check_regs (hegel_testcase *tc, int step)
{
  if (memcmp (ur_mmio, model, sizeof model)) {
    ur_dump_diff (tc, model);
    HEGEL_ASSERT (0, "register file diverged from the model after step %d", step);
  }
  HEGEL_ASSERT (ur_lock_depth == 0, "lock left held after step %d", step);
}

static void test_conf_model (hegel_testcase *tc)
{
  ur_setup (tc, true);
  memcpy (model, ur_mmio, sizeof model);
  char msg[200];
  int nops = hegel_draw_int (tc, 1, 30);
  hegel_start_span (tc, HEGEL_SPAN_LIST);
  for (int step = 0; step < nops; step++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    int op = hegel_draw_int (tc, 0, 3);
    if (op == 0) {                         /* pin_config_set */
      unsigned int pin = draw_pin (tc);
      unsigned int n = (unsigned int) hegel_draw_int (tc, 1, 4);
      unsigned long cfgs[4];
      for (unsigned int i = 0; i < n; i++)
        cfgs[i] = ur_draw_config (tc);
      snprintf (msg, sizeof msg, "step %d: set pin %u, %u configs, first %#lx", step, pin, n,
                cfgs[0]);
      hegel_note (tc, msg);
      int exp = model_pin_set (pin, cfgs, n);
      int got = ur_pinconf_ops.pin_config_set (ur_pctldev, pin, cfgs, n);
      HEGEL_ASSERT (got == exp, "step %d: pin_config_set(pin %u) = %d, model %d", step, pin,
                    got, exp);
    } else if (op == 1) {                  /* pin_config_group_set */
      unsigned int np = (unsigned int) hegel_draw_int (tc, 0, 6);
      unsigned int pins[6];
      for (unsigned int i = 0; i < np; i++)
        pins[i] = draw_pin (tc);
      unsigned int n = (unsigned int) hegel_draw_int (tc, 1, 3);
      unsigned long cfgs[3];
      for (unsigned int i = 0; i < n; i++)
        cfgs[i] = ur_draw_config (tc);
      unsigned int sel = ur_add_group (pins, np, "gpio");
      snprintf (msg, sizeof msg, "step %d: group_set grp%u (%u pins, first %u), %u configs",
                step, sel, np, np ? pins[0] : 0, n);
      hegel_note (tc, msg);
      int exp = 0;
      for (unsigned int i = 0; i < np && !exp; i++)
        exp = model_pin_set (pins[i], cfgs, n);
      int got = ur_pinconf_ops.pin_config_group_set (ur_pctldev, sel, cfgs, n);
      HEGEL_ASSERT (got == exp, "step %d: pin_config_group_set = %d, model %d", step, got, exp);
    } else if (op == 2) {                  /* pin_config_get */
      unsigned int pin = draw_pin (tc);
      unsigned long q = ur_draw_config (tc), mq = q;
      int exp = model_pin_get (pin, &mq);
      int got = ur_pinconf_ops.pin_config_get (ur_pctldev, pin, &q);
      HEGEL_ASSERT (got == exp, "step %d: pin_config_get(pin %u, param %d) = %d, model %d",
                    step, pin, (int) pinconf_to_config_param (mq), got, exp);
      if (!got)
        HEGEL_ASSERT (q == mq, "step %d: get(pin %u) = %#lx, model %#lx", step, pin, q, mq);
    } else {                               /* pin_config_group_get */
      unsigned int np = (unsigned int) hegel_draw_int (tc, 0, 4);
      unsigned int pins[4];
      for (unsigned int i = 0; i < np; i++)
        pins[i] = draw_pin (tc);
      unsigned int sel = ur_add_group (pins, np, "gpio");
      unsigned long q = ur_draw_config (tc), mq = q;
      int exp = np ? model_pin_get (pins[0], &mq) : -EINVAL;
      int got = ur_pinconf_ops.pin_config_group_get (ur_pctldev, sel, &q);
      HEGEL_ASSERT (got == exp, "step %d: pin_config_group_get(%u pins) = %d, model %d", step,
                    np, got, exp);
      if (!got)
        HEGEL_ASSERT (q == mq, "step %d: group get = %#lx, model %#lx", step, q, mq);
    }
    check_regs (tc, step);
    hegel_stop_span (tc, 0);
  }
  hegel_stop_span (tc, 0);

  /* a selector that names no group is refused, not dereferenced */
  unsigned long q = pinconf_to_config_packed (PIN_CONFIG_DRIVE_STRENGTH, 0);
  int r = ur_pinconf_ops.pin_config_group_get (ur_pctldev, ur_pctldev->num_groups + 3, &q);
  HEGEL_ASSERT (r == -EINVAL, "group_get on a missing selector = %d", r);
}

int main (void)
{
  hegel_run_test_n (test_conf_model, 1000);
  return 0;
}
