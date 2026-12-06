/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Generators for the clk-cs2000-cp.c tests (dynamic mode: CLK_IN is the
** parent).  Include AFTER "clk-cs2000-cp.c".  Domain, from the CS2000
** datasheet as the driver describes it: CLK_IN 50 Hz .. 30 MHz, CLK_OUT
** 6 .. 75 MHz, and a ratio below 2^20 (the largest the 20.12 format holds).
** Rates are biased toward ratio ~ 4096, where the driver switches between
** the 12.20 and 20.12 formats. */
#ifndef DRV_CS2000_GEN_H
#define DRV_CS2000_GEN_H

#define DRV_CS2000_IN_MIN   50UL
#define DRV_CS2000_IN_MAX   30000000UL
#define DRV_CS2000_OUT_MIN  6000000UL
#define DRV_CS2000_OUT_MAX  75000000UL

/* CLK_IN rate; half the time in the band where an output rate can have a
** ratio near 4096 (6 MHz / 4100 .. 75 MHz / 4090). */
static unsigned long drv_cs2000_draw_parent (hegel_testcase *tc)
{
  if (hegel_draw_bool (tc))
    return (unsigned long)hegel_draw_u64 (tc, DRV_CS2000_IN_MIN, DRV_CS2000_IN_MAX);
  return (unsigned long)hegel_draw_u64 (tc, DRV_CS2000_OUT_MIN / 4100, DRV_CS2000_OUT_MAX / 4090);
}

/* CLK_OUT rate for parent p; half the time with an integer ratio part
** within a few units of 4096. */
static unsigned long drv_cs2000_draw_rate (hegel_testcase *tc, unsigned long p)
{
  unsigned long r;

  if (hegel_draw_bool (tc)) {
    r = (unsigned long)hegel_draw_u64 (tc, DRV_CS2000_OUT_MIN, DRV_CS2000_OUT_MAX);
  } else {
    unsigned long q = (unsigned long)hegel_draw_u64 (tc, 4093, 4099);
    r = q * p + (unsigned long)hegel_draw_u64 (tc, 0, p - 1);
  }
  hegel_assume (tc, r >= DRV_CS2000_OUT_MIN && r <= DRV_CS2000_OUT_MAX);
  hegel_assume (tc, r / p < (1UL << 20));
  return r;
}

static void drv_cs2000_draw (hegel_testcase *tc, unsigned long *parent, unsigned long *rate)
{
  *parent = drv_cs2000_draw_parent (tc);
  *rate = drv_cs2000_draw_rate (tc, *parent);
}

static void drv_cs2000_init (struct cs2000_priv *priv, struct i2c_client *client)
{
  memset (priv, 0, sizeof *priv);
  memset (client, 0, sizeof *client);
  memset (&drv_fake_regmap, 0, sizeof drv_fake_regmap);
  priv->client = client;
  priv->regmap = &drv_fake_regmap;
  priv->dynamic_mode = true;
  priv->lf_ratio = true; /* what cs2000_clk_register sets in dynamic mode */
}

#endif
