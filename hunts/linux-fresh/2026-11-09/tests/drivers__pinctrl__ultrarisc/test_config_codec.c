/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The two conf codecs on their own, over any packed config and any 32-bit
** register value:
**   - ur_config_to_hw: returns 0, -EINVAL (unknown drive strength),
**     -ENOTSUPP (PERSIST_STATE, the code gpiolib treats as optional) or
**     -EOPNOTSUPP (anything else), matching a reference written from the
**     register description; on error *conf is untouched; on success only
**     the field of the param (pull bits 3:2 or drive bits 1:0) changes.
**   - ur_hw_to_config: matches the reference decode; on error *config is
**     untouched.
**   - decode then encode: for a nibble whose pull field is valid (0..2),
**     the params that decode successfully re-encode it exactly. */
#include "ur_harness.h"

static void test_config_to_hw (hegel_testcase *tc)
{
  unsigned long cfg = ur_draw_config (tc);
  u32 conf = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  u32 got = conf, exp_nib = conf & 0xfu;
  int exp = ur_model_apply (cfg, &exp_nib);
  int ret = ur_config_to_hw (cfg, &got);
  char msg[96];
  snprintf (msg, sizeof msg, "config %#lx conf %#x", cfg, conf);
  hegel_note (tc, msg);
  HEGEL_ASSERT (ret == exp, "ur_config_to_hw = %d, reference %d", ret, exp);
  HEGEL_ASSERT (ret == 0 || ret == -EINVAL || ret == -ENOTSUPP || ret == -EOPNOTSUPP,
                "unexpected error code %d", ret);
  if (ret) {
    HEGEL_ASSERT (got == conf, "failed encode modified conf: %#x -> %#x", conf, got);
  } else {
    HEGEL_ASSERT ((got & ~0xfu) == (conf & ~0xfu), "encode touched bits above the nibble: "
                  "%#x -> %#x", conf, got);
    HEGEL_ASSERT ((got & 0xfu) == exp_nib, "nibble %#x, reference %#x", got & 0xfu, exp_nib);
  }
}

static int ref_decode (u32 nib, enum pin_config_param p, u32 *arg)
{
  u32 pull = (nib >> 2) & 3u, drive = nib & 3u;
  switch (p) {
  case PIN_CONFIG_BIAS_DISABLE:
  case PIN_CONFIG_BIAS_HIGH_IMPEDANCE: *arg = 1; return pull == 0 ? 0 : -EINVAL;
  case PIN_CONFIG_BIAS_PULL_UP: *arg = 1; return pull == 1 ? 0 : -EINVAL;
  case PIN_CONFIG_BIAS_PULL_DOWN:
  case PIN_CONFIG_BIAS_PULL_PIN_DEFAULT: *arg = 1; return pull == 2 ? 0 : -EINVAL;
  case PIN_CONFIG_DRIVE_STRENGTH: *arg = ur_strengths[drive]; return 0;
  default: return -EINVAL;
  }
}

static void test_hw_to_config (hegel_testcase *tc)
{
  u32 conf = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  enum pin_config_param p = (enum pin_config_param) (hegel_draw_int (tc, 0, 1)
                                                     ? hegel_draw_int (tc, 0, 9)
                                                     : hegel_draw_int (tc, 0, 0xff));
  u32 junk = (u32) hegel_draw_int (tc, 0, 0xffffff);
  unsigned long cfg = pinconf_to_config_packed (p, junk), orig = cfg;
  u32 arg = 0;
  int exp = ref_decode (conf & 0xfu, p, &arg);
  int ret = ur_hw_to_config (&cfg, conf & 0xfu);
  char msg[96];
  snprintf (msg, sizeof msg, "param %d conf nibble %#x", (int) p, conf & 0xfu);
  hegel_note (tc, msg);
  HEGEL_ASSERT (ret == exp, "ur_hw_to_config = %d, reference %d", ret, exp);
  if (ret)
    HEGEL_ASSERT (cfg == orig, "failed decode modified *config: %#lx -> %#lx", orig, cfg);
  else
    HEGEL_ASSERT (cfg == pinconf_to_config_packed (p, arg), "decoded %#lx, reference %#lx", cfg,
                  pinconf_to_config_packed (p, arg));
}

static void test_decode_encode (hegel_testcase *tc)
{
  u32 nib = (u32) hegel_draw_int (tc, 0, 15);
  hegel_assume (tc, ((nib >> 2) & 3u) != 3u);
  static const enum pin_config_param ps[] = {
    PIN_CONFIG_BIAS_DISABLE, PIN_CONFIG_BIAS_HIGH_IMPEDANCE, PIN_CONFIG_BIAS_PULL_UP,
    PIN_CONFIG_BIAS_PULL_DOWN, PIN_CONFIG_BIAS_PULL_PIN_DEFAULT, PIN_CONFIG_DRIVE_STRENGTH,
  };
  u32 rebuilt = (u32) hegel_draw_int (tc, 0, 15) | 0x30u;   /* garbage start */
  int decoded = 0;
  for (size_t i = 0; i < ARRAY_SIZE (ps); i++) {
    unsigned long cfg = pinconf_to_config_packed (ps[i], 0);
    if (ur_hw_to_config (&cfg, nib))
      continue;
    decoded++;
    int ret = ur_config_to_hw (cfg, &rebuilt);
    HEGEL_ASSERT (ret == 0, "re-encoding decoded config %#lx failed: %d", cfg, ret);
  }
  HEGEL_ASSERT (decoded >= 2, "nibble %#x decoded to only %d params", nib, decoded);
  HEGEL_ASSERT ((rebuilt & 0xfu) == nib, "nibble %#x decoded and re-encoded to %#x", nib,
                rebuilt & 0xfu);
}

int main (void)
{
  hegel_suite *s = hegel_suite_new ();
  hegel_suite_add (s, "config_to_hw", test_config_to_hw);
  hegel_suite_add (s, "hw_to_config", test_hw_to_config);
  hegel_suite_add (s, "decode_encode", test_decode_encode);
  int rc = hegel_suite_run (s);
  hegel_suite_free (s);
  return rc;
}
