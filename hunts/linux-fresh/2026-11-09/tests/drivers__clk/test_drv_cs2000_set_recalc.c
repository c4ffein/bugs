/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* clk-cs2000-cp.c, dynamic mode: __cs2000_set_rate(rate, parent) picks
** the ratio format (cs2000_select_ratio_mode: 20.12 when rate / parent >
** 4096, else 12.20), stores the ratio in the four ratio registers, and
** cs2000_recalc_rate must then give back the rate to within the format's
** resolution: 0 <= rate - recalc <= parent / 4096 + 1 (20.12; 12.20 is
** finer).  The 12.20 format holds ratios below 4096 only; the mode test
** uses integer division, so 4096 <= rate/parent < 4097 is the boundary to
** watch (the generator biases toward it).  Also: the ratio survives the
** registers (cs2000_ratio_get == cs2000_rate_to_ratio) and FUNC_CFG2's
** LFRATIO bit matches priv->lf_ratio. */
#include <stdio.h>
#include "hegel_c.h"
#include "clk-cs2000-cp.c"
#include "drv_cs2000_gen.h"

static void test_cs2000_set_recalc (hegel_testcase *tc)
{
  unsigned long parent, rate;
  struct cs2000_priv priv;
  struct i2c_client client;
  char buf[200];

  drv_cs2000_draw (tc, &parent, &rate);
  drv_cs2000_init (&priv, &client);
  snprintf (buf, sizeof buf, "parent=%lu rate=%lu (ratio %lu + %lu/%lu)",
            parent, rate, rate / parent, rate % parent, parent);
  hegel_note (tc, buf);

  int err = __cs2000_set_rate (&priv, 0, rate, parent);
  HEGEL_ASSERT (err == 0, "__cs2000_set_rate = %d", err);

  u32 want = cs2000_rate_to_ratio (parent, rate, priv.lf_ratio);
  u32 got = cs2000_ratio_get (&priv, 0);
  HEGEL_ASSERT (got == want, "ratio 0x%08x read back as 0x%08x", want, got);
  unsigned int cfg2 = drv_fake_regmap.regs[FUNC_CFG2] & LFRATIO_MASK;
  HEGEL_ASSERT (cfg2 == (priv.lf_ratio ? LFRATIO_20_12 : LFRATIO_12_20),
                "FUNC_CFG2 LFRATIO bit 0x%x does not match lf_ratio=%d", cfg2, (int)priv.lf_ratio);

  unsigned long back = cs2000_recalc_rate (&priv.hw, parent);
  snprintf (buf, sizeof buf, "lf_ratio=%d ratio=0x%08x recalc=%lu", (int)priv.lf_ratio, got, back);
  hegel_note (tc, buf);
  HEGEL_ASSERT (back <= rate && rate - back <= parent / 4096 + 1,
                "set_rate(%lu) with parent %lu: recalc says %lu (lf_ratio=%d)",
                rate, parent, back, (int)priv.lf_ratio);
}

int main (void)
{
  hegel_run_test_n (test_cs2000_set_recalc, 1500);
  return 0;
}
