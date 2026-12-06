/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property: for every registered DP1000 pin and every config the driver
** accepts, pin_config_set(pin, {cfg}) followed by pin_config_get(pin,
** param(cfg)) reads back what was set (bias params report 1, drive
** strength reports the mA value set), and the other half of the conf
** nibble (drive vs pull) is left as it was. */
#include "ur_harness.h"

static void test_conf_roundtrip (hegel_testcase *tc)
{
  ur_setup (tc, true);
  unsigned int pin = (unsigned int) hegel_draw_int (tc, 0, UR_NPINS - 1);
  int kind = hegel_draw_int (tc, 0, 5);
  enum pin_config_param params[] = {
    PIN_CONFIG_BIAS_DISABLE, PIN_CONFIG_BIAS_HIGH_IMPEDANCE, PIN_CONFIG_BIAS_PULL_UP,
    PIN_CONFIG_BIAS_PULL_DOWN, PIN_CONFIG_BIAS_PULL_PIN_DEFAULT, PIN_CONFIG_DRIVE_STRENGTH,
  };
  enum pin_config_param param = params[kind];
  u32 arg = param == PIN_CONFIG_DRIVE_STRENGTH ? ur_strengths[hegel_draw_int (tc, 0, 3)] : 1;
  unsigned long cfg = pinconf_to_config_packed (param, arg);
  char msg[128];
  snprintf (msg, sizeof msg, "pin %u param %d arg %u, nibble before %#x", pin, (int) param,
            arg, ur_conf_nibble (ur_mmio, pin));
  hegel_note (tc, msg);

  u32 before = ur_conf_nibble (ur_mmio, pin);
  int ret = ur_pinconf_ops.pin_config_set (ur_pctldev, pin, &cfg, 1);
  HEGEL_ASSERT (ret == 0, "pin_config_set(pin %u, param %d, arg %u) = %d", pin, (int) param,
                arg, ret);
  u32 after = ur_conf_nibble (ur_mmio, pin);
  if (param == PIN_CONFIG_DRIVE_STRENGTH)
    HEGEL_ASSERT ((after & 0xcu) == (before & 0xcu),
                  "drive-strength write changed the pull bits: %#x -> %#x", before, after);
  else
    HEGEL_ASSERT ((after & 0x3u) == (before & 0x3u),
                  "bias write changed the drive bits: %#x -> %#x", before, after);

  unsigned long q = pinconf_to_config_packed (param, 0);
  ret = ur_pinconf_ops.pin_config_get (ur_pctldev, pin, &q);
  HEGEL_ASSERT (ret == 0, "pin_config_get(pin %u, param %d) after set = %d", pin, (int) param,
                ret);
  HEGEL_ASSERT (pinconf_to_config_param (q) == param, "get changed the param: %d -> %d",
                (int) param, (int) pinconf_to_config_param (q));
  HEGEL_ASSERT (pinconf_to_config_argument (q) == arg, "get(param %d) = %u, set %u",
                (int) param, pinconf_to_config_argument (q), arg);

  /* the drive strength always reads back as one of the four table values */
  unsigned long d = pinconf_to_config_packed (PIN_CONFIG_DRIVE_STRENGTH, 0);
  ret = ur_pinconf_ops.pin_config_get (ur_pctldev, pin, &d);
  HEGEL_ASSERT (ret == 0, "drive strength unreadable: %d", ret);
  u32 ma = pinconf_to_config_argument (d);
  HEGEL_ASSERT (ma == 20 || ma == 27 || ma == 33 || ma == 40, "drive strength %u mA", ma);
  HEGEL_ASSERT (ur_lock_depth == 0, "lock left held: depth %d", ur_lock_depth);
}

int main (void)
{
  hegel_run_test_n (test_conf_roundtrip, 1000);
  return 0;
}
