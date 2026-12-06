/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for drivers/clk/spear.
**
** The SPEAr synthesizer drivers (clk.c, clk-aux-synth.c, clk-frac-synth.c,
** clk-gpt-synth.c, clk-vco-pll.c) are #included straight from the kernel
** checkout, over the shims in shim/linux/.  The common clock framework is
** replaced by a small registry: every clk_register* call records a clock
** (name, kind, parents, register field), parents are looked up by name, and
** a clock's rate is computed through the tree (recalc_rate for the SPEAr
** synthesizers, fixed/factor/divider/gate/mux semantics for the generic
** kinds; a mux follows its register field).  A SoC test additionally
** #includes spear6xx_clock.c / spear1310_clock.c / spear1340_clock.c and
** runs the SoC's init function on plain memory standing in for its MMIO.
**
** Also here: helpers that drive a set_rate the way the clock framework does
** for a CLK_SET_RATE_PARENT child (determine on the child, determine on the
** parent at the child's best_parent_rate, set the parent, set the child). */
#ifndef SPEAR_FW_H
#define SPEAR_FW_H

#include <stdarg.h>
#include "hegel_c.h"

#include <linux/clk-provider.h>
#include <linux/clkdev.h>
#include <linux/io.h>
#include <linux/err.h>

#include "clk.c"
#undef pr_fmt
#include "clk-aux-synth.c"
#undef pr_fmt
#include "clk-frac-synth.c"
#undef pr_fmt
#include "clk-gpt-synth.c"
#undef pr_fmt
#include "clk-vco-pll.c"
#undef pr_fmt

/* ---- WARN accounting ---------------------------------------------------- */

static int fw_warns;
static const char *fw_warn_file;
static int fw_warn_line;

void shim_warn_hit (const char *file, int line)
{
  fw_warns++;
  fw_warn_file = file;
  fw_warn_line = line;
}

/* ---- the registry ------------------------------------------------------- */

enum fw_kind { FW_FIXED_RATE, FW_FIXED_FACTOR, FW_GATE, FW_MUX, FW_DIVIDER, FW_OPS };

#define FW_MAX_PARENTS 8

struct clk {
  char name[64];
  enum fw_kind kind;
  struct clk_hw *hw;
  struct clk_hw own_hw;
  const struct clk_ops *ops;
  const char *parents[FW_MAX_PARENTS];
  int nparents;
  unsigned long flags;
  unsigned long fixed_rate;
  unsigned mult, div;
  void *reg;
  unsigned shift, width, bit;
  bool unregistered;
};

#define FW_MAX 512
static struct clk *fw_clks[FW_MAX];
static int fw_nclks;
static int fw_registry_full;
static int fw_clkdev_null;     /* clk_register_clkdev called with NULL/ERR clk */

static struct clk *fw_new (const char *name, enum fw_kind kind, unsigned long flags)
{
  if (fw_nclks >= FW_MAX) {
    fw_registry_full++;
    return NULL;
  }
  struct clk *c = calloc (1, sizeof *c);
  if (!c)
    return NULL;
  snprintf (c->name, sizeof c->name, "%s", name ? name : "(null)");
  c->kind = kind;
  c->flags = flags;
  c->hw = &c->own_hw;
  c->own_hw.clk = c;
  fw_clks[fw_nclks++] = c;
  return c;
}

static void fw_set_parents (struct clk *c, const char * const *names, int n)
{
  if (n > FW_MAX_PARENTS)
    n = FW_MAX_PARENTS;
  for (int i = 0; i < n; i++)
    c->parents[i] = names[i];
  c->nparents = n;
}

static struct clk *fw_find (const char *name)
{
  if (!name)
    return NULL;
  for (int i = fw_nclks - 1; i >= 0; i--)
    if (!fw_clks[i]->unregistered && strcmp (fw_clks[i]->name, name) == 0)
      return fw_clks[i];
  return NULL;
}

static struct clk *fw_parent (const struct clk *c)
{
  int idx = 0;
  if (!c || c->nparents == 0)
    return NULL;
  if (c->kind == FW_MUX && c->reg) {
    u32 v = readl_relaxed (c->reg);
    idx = (int) ((v >> c->shift) & ((1u << c->width) - 1));
    if (idx >= c->nparents)
      return NULL;
  }
  return fw_find (c->parents[idx]);
}

static unsigned long fw_rate_depth (const struct clk *c, int depth)
{
  if (!c || depth > 64)
    return 0;
  unsigned long prate = fw_rate_depth (fw_parent (c), depth + 1);
  switch (c->kind) {
  case FW_FIXED_RATE:
    return c->fixed_rate;
  case FW_FIXED_FACTOR:
    return c->div ? prate * c->mult / c->div : 0;
  case FW_GATE:
  case FW_MUX:
    return prate;
  case FW_DIVIDER: {
    u32 v = c->reg ? readl_relaxed (c->reg) : 0;
    u32 d = ((v >> c->shift) & ((1u << c->width) - 1)) + 1;
    return prate / d;
  }
  case FW_OPS:
    return c->ops && c->ops->recalc_rate ? c->ops->recalc_rate (c->hw, prate) : prate;
  }
  return 0;
}

static unsigned long fw_rate (const struct clk *c) { return fw_rate_depth (c, 0); }

struct clk *clk_register (struct device *dev, struct clk_hw *hw)
{
  (void) dev;
  if (!hw || !hw->init)
    return ERR_PTR (-EINVAL);
  struct clk *c = fw_new (hw->init->name, FW_OPS, hw->init->flags);
  if (!c)
    return ERR_PTR (-ENOMEM);
  c->hw = hw;
  c->ops = hw->init->ops;
  fw_set_parents (c, hw->init->parent_names, hw->init->num_parents);
  hw->clk = c;
  hw->init = NULL;   /* as __clk_register: init data is on the caller's stack */
  return c;
}

void clk_unregister (struct clk *clk)
{
  if (clk && !IS_ERR (clk))
    clk->unregistered = true;
}

struct clk_hw *clk_hw_get_parent (const struct clk_hw *hw)
{
  if (!hw || !hw->clk)
    return NULL;
  struct clk *p = fw_parent (hw->clk);
  return p ? p->hw : NULL;
}

unsigned long clk_hw_get_rate (const struct clk_hw *hw)
{
  return hw && hw->clk ? fw_rate (hw->clk) : 0;
}

struct clk *clk_register_fixed_rate (struct device *dev, const char *name,
                                     const char *parent_name, unsigned long flags,
                                     unsigned long fixed_rate)
{
  (void) dev;
  struct clk *c = fw_new (name, FW_FIXED_RATE, flags);
  if (!c)
    return ERR_PTR (-ENOMEM);
  if (parent_name)
    fw_set_parents (c, &parent_name, 1);
  c->fixed_rate = fixed_rate;
  return c;
}

struct clk *clk_register_fixed_factor (struct device *dev, const char *name,
                                       const char *parent_name, unsigned long flags,
                                       unsigned int mult, unsigned int div)
{
  (void) dev;
  struct clk *c = fw_new (name, FW_FIXED_FACTOR, flags);
  if (!c)
    return ERR_PTR (-ENOMEM);
  fw_set_parents (c, &parent_name, 1);
  c->mult = mult;
  c->div = div;
  return c;
}

struct clk *clk_register_gate (struct device *dev, const char *name,
                               const char *parent_name, unsigned long flags,
                               void __iomem *reg, u8 bit_idx, u8 clk_gate_flags,
                               spinlock_t *lock)
{
  (void) dev; (void) clk_gate_flags; (void) lock;
  struct clk *c = fw_new (name, FW_GATE, flags);
  if (!c)
    return ERR_PTR (-ENOMEM);
  fw_set_parents (c, &parent_name, 1);
  c->reg = reg;
  c->bit = bit_idx;
  return c;
}

struct clk *clk_register_mux (struct device *dev, const char *name,
                              const char * const *parent_names, u8 num_parents,
                              unsigned long flags, void __iomem *reg, u8 shift,
                              u8 width, u8 clk_mux_flags, spinlock_t *lock)
{
  (void) dev; (void) clk_mux_flags; (void) lock;
  struct clk *c = fw_new (name, FW_MUX, flags);
  if (!c)
    return ERR_PTR (-ENOMEM);
  fw_set_parents (c, parent_names, num_parents);
  c->reg = reg;
  c->shift = shift;
  c->width = width;
  return c;
}

struct clk *clk_register_divider (struct device *dev, const char *name,
                                  const char *parent_name, unsigned long flags,
                                  void __iomem *reg, u8 shift, u8 width,
                                  u8 clk_divider_flags, spinlock_t *lock)
{
  (void) dev; (void) clk_divider_flags; (void) lock;
  struct clk *c = fw_new (name, FW_DIVIDER, flags);
  if (!c)
    return ERR_PTR (-ENOMEM);
  fw_set_parents (c, &parent_name, 1);
  c->reg = reg;
  c->shift = shift;
  c->width = width;
  return c;
}

int clk_register_clkdev (struct clk *clk, const char *con_id, const char *dev_fmt, ...)
{
  (void) con_id; (void) dev_fmt;
  if (IS_ERR_OR_NULL (clk)) {
    fw_clkdev_null++;
    return -EINVAL;
  }
  return 0;
}

/* ---- typing the SPEAr clocks ------------------------------------------- */

enum fw_spear { SP_NONE, SP_AUX, SP_FRAC, SP_GPT, SP_VCO, SP_PLL };

static enum fw_spear fw_spear_kind (const struct clk *c)
{
  if (!c || c->kind != FW_OPS)
    return SP_NONE;
  if (c->ops == &clk_aux_ops) return SP_AUX;
  if (c->ops == &clk_frac_ops) return SP_FRAC;
  if (c->ops == &clk_gpt_ops) return SP_GPT;
  if (c->ops == &clk_vco_ops) return SP_VCO;
  if (c->ops == &clk_pll_ops) return SP_PLL;
  return SP_NONE;
}

static int fw_count_kind (enum fw_spear k)
{
  int n = 0;
  for (int i = 0; i < fw_nclks; i++)
    if (fw_spear_kind (fw_clks[i]) == k)
      n++;
  return n;
}

static struct clk *fw_nth_kind (enum fw_spear k, int nth)
{
  for (int i = 0; i < fw_nclks; i++)
    if (fw_spear_kind (fw_clks[i]) == k && nth-- == 0)
      return fw_clks[i];
  return NULL;
}

/* calc_rate of entry i of a synthesizer's table, at parent rate prate */
static unsigned long fw_calc (struct clk *c, unsigned long prate, int i)
{
  switch (fw_spear_kind (c)) {
  case SP_AUX: return aux_calc_rate (c->hw, prate, i);
  case SP_FRAC: return frac_calc_rate (c->hw, prate, i);
  case SP_GPT: return gpt_calc_rate (c->hw, prate, i);
  case SP_VCO: return vco_calc_rate (c->hw, prate, i);
  default: return 0;
  }
}

static int fw_table_len (struct clk *c)
{
  switch (fw_spear_kind (c)) {
  case SP_AUX: return to_clk_aux (c->hw)->rtbl_cnt;
  case SP_FRAC: return to_clk_frac (c->hw)->rtbl_cnt;
  case SP_GPT: return to_clk_gpt (c->hw)->rtbl_cnt;
  case SP_VCO: return to_clk_vco (c->hw)->rtbl_cnt;
  case SP_PLL: return to_clk_pll (c->hw)->vco->rtbl_cnt;
  default: return 0;
  }
}

/* determine_rate as the framework calls it */
static unsigned long fw_determine (struct clk *c, unsigned long rate,
                                   unsigned long *best_parent_rate)
{
  struct clk_rate_request req;
  memset (&req, 0, sizeof req);
  req.rate = rate;
  req.min_rate = 0;
  req.max_rate = ~0UL;
  req.best_parent_rate = *best_parent_rate;
  c->ops->determine_rate (c->hw, &req);
  *best_parent_rate = req.best_parent_rate;
  return req.rate;
}

/* ---- a stand-alone synthesizer, for table-level tests ------------------- */

/* Register one synthesizer over a fixed-rate parent "fw_parent_clk". */
static struct clk *fw_fixed_parent (unsigned long rate)
{
  return clk_register_fixed_rate (NULL, "fw_parent_clk", NULL, 0, rate);
}

static void fw_reset (void)
{
  for (int i = 0; i < fw_nclks; i++)
    free (fw_clks[i]);
  fw_nclks = 0;
  fw_registry_full = 0;
  fw_clkdev_null = 0;
  fw_warns = 0;
  fw_warn_file = NULL;
  fw_warn_line = 0;
}

#endif
