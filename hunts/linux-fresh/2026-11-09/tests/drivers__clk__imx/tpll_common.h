/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Common harness of the PLL14xx tests: drivers/clk/imx/clk-pll14xx.c in
** this translation unit, a register model of the PLL block (GNRL_CTL,
** DIV_CTL0, DIV_CTL1, SSCG_CTRL at base + 0x0/0x4/0x8/0xc), and generators.
**
** Register model: plain 32-bit storage, except GNRL_CTL bit 31 (LOCK) which
** reads 1 once RST (bit 9) has been high for `lock_after` reads of GNRL_CTL
** and the PLL "can lock" (both drawn); writes to bit 31 are ignored.
** Accesses outside the block are recorded as bad.  Every write is logged
** (register, value) for ordering checks. */
#ifndef TPLL_COMMON_H
#define TPLL_COMMON_H

#include "hegel_c.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "drivers/clk/imx/clk-pll14xx.c"

#define TPLL_BASE ((uintptr_t) 0x30360000u)
enum { R_GNRL = 0, R_DIV0 = 1, R_DIV1 = 2, R_SSCG = 3 };

#define TPLL_LOG 64
struct tpll_model {
  uint32_t reg[4];
  int      can_lock;
  unsigned lock_after;
  unsigned reads_since_rst;
  int      bad;
  unsigned nlog;
  int      log_reg[TPLL_LOG];
  uint32_t log_val[TPLL_LOG];
};
static struct tpll_model PM;

static int tpll_decode (uintptr_t a)
{
  if (a < TPLL_BASE || a >= TPLL_BASE + 16 || (a - TPLL_BASE) % 4) {
    PM.bad++;
    return -1;
  }
  return (int) ((a - TPLL_BASE) / 4);
}

static uint32_t tpll_read (uintptr_t a)
{
  int r = tpll_decode (a);
  if (r < 0)
    return 0;
  if (r != R_GNRL)
    return PM.reg[r];
  uint32_t v = PM.reg[R_GNRL] & ~LOCK_STATUS;
  if (PM.reg[R_GNRL] & RST_MASK) {
    if (PM.can_lock && PM.reads_since_rst >= PM.lock_after)
      v |= LOCK_STATUS;
    PM.reads_since_rst++;
  }
  return v;
}

static void tpll_write (uintptr_t a, uint32_t v)
{
  int r = tpll_decode (a);
  if (r < 0)
    return;
  if (PM.nlog < TPLL_LOG) {
    PM.log_reg[PM.nlog] = r;
    PM.log_val[PM.nlog] = v;
  }
  PM.nlog++;
  if (r == R_GNRL) {
    if (!(v & RST_MASK) || !(PM.reg[R_GNRL] & RST_MASK))
      PM.reads_since_rst = 0;          /* reset asserted or released anew */
    PM.reg[R_GNRL] = v & ~LOCK_STATUS;
    return;
  }
  PM.reg[r] = v;
}

static void tpll_reset_model (void)
{
  memset (&PM, 0, sizeof PM);
  shim_mmio_read = tpll_read;
  shim_mmio_write = tpll_write;
}

/* fout as the PLL computes it, in exact 128-bit arithmetic then floored:
** (m * 65536 + k) * prate / (p * 65536 * 2^s) */
static uint64_t tpll_fout (int m, int p, int s, int k, uint64_t prate)
{
  __int128 num = (__int128) ((int64_t) m * 65536 + k) * (__int128) prate;
  __int128 den = (__int128) p * 65536 * ((__int128) 1 << s);
  if (num < 0 || den <= 0)
    return 0;
  return (uint64_t) (num / den);
}

/* Draw valid divider settings (the constraints in calc_settings' comment)
** and store them in DIV_CTL0 / DIV_CTL1. */
static void tpll_draw_dividers (hegel_testcase * tc, int * m, int * p, int * s, int * k)
{
  *p = hegel_draw_int (tc, 1, 63);
  *m = hegel_draw_int (tc, 64, 1023);
  *s = hegel_draw_int (tc, 0, 6);
  *k = hegel_draw_int (tc, -32768, 32767);
  PM.reg[R_DIV0] = FIELD_PREP (MDIV_MASK, (u32) *m) | FIELD_PREP (PDIV_MASK, (u32) *p)
                   | FIELD_PREP (SDIV_MASK, (u32) *s);
  PM.reg[R_DIV1] = FIELD_PREP (KDIV_MASK, (u32) (u16) (s16) *k);
}

/* Register a PLL of the given type through the driver's constructor. */
static struct clk_hw * tpll_register (const struct imx_pll14xx_clk * pc)
{
  shim_nclks = 0;
  shim_clk_register_ret = 0;
  return imx_dev_clk_hw_pll14xx (NULL, "pll-under-test", "osc_24m",
                                 (void __iomem *) TPLL_BASE, pc);
}

static const struct clk_ops * tpll_ops (struct clk_hw * hw)
{
  struct shim_clk_rec * r = shim_clk_find (hw);
  return r ? r->ops : NULL;
}

/* parent (reference) rate: the 24 MHz oscillator most boards use, or any
** 10..100 MHz */
static unsigned long tpll_draw_prate (hegel_testcase * tc)
{
  if (hegel_draw_int (tc, 0, 1))
    return 24000000UL;
  return (unsigned long) hegel_draw_int (tc, 10000000, 100000000);
}

static void tpll_free (struct clk_hw * hw)
{
  if (hw && !IS_ERR (hw))
    free (to_clk_pll14xx (hw));
}

#endif
