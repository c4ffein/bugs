/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shim: the clock-provider API the imx clock drivers use.  The clk core is
** not here: clk_hw_register records the clock (name, ops, parent rate the
** test chose) in a small table and clears hw->init, as the core does after
** copying it; clk_hw_get_name / _get_parent / _get_rate answer from it.
** Registration can be made to fail (shim_clk_register_ret).  The generic
** register helpers clk.h's inline wrappers call are macros returning NULL. */
#ifndef SHIM_LINUX_CLK_PROVIDER_H
#define SHIM_LINUX_CLK_PROVIDER_H
#include <string.h>
#include <linux/types.h>
#include <linux/kernel.h>
#include <linux/err.h>
#include <linux/bits.h>
#include <linux/spinlock.h>
#include "include/dt-bindings/clock/clock.h"

struct clk;
struct clk_core;
struct device;
struct device_node;
struct clk_hw;

#define CLK_SET_RATE_GATE        BIT(0)
#define CLK_SET_PARENT_GATE      BIT(1)
#define CLK_SET_RATE_PARENT      BIT(2)
#define CLK_IGNORE_UNUSED        BIT(3)
#define CLK_GET_RATE_NOCACHE     BIT(6)
#define CLK_SET_RATE_NO_REPARENT BIT(7)
#define CLK_IS_CRITICAL          BIT(11)
#define CLK_OPS_PARENT_ENABLE    BIT(12)
#define CLK_DIVIDER_ROUND_CLOSEST BIT(4)

struct clk_rate_request {
  struct clk_core * core;
  unsigned long rate;
  unsigned long min_rate;
  unsigned long max_rate;
  unsigned long best_parent_rate;
  struct clk_hw * best_parent_hw;
};

enum clk_ssc_method {
  CLK_SPREAD_NO     = CLK_SSC_NO_SPREAD,
  CLK_SPREAD_CENTER = CLK_SSC_CENTER_SPREAD,
  CLK_SPREAD_UP     = CLK_SSC_UP_SPREAD,
  CLK_SPREAD_DOWN   = CLK_SSC_DOWN_SPREAD,
};

struct clk_spread_spectrum {
  u32 modfreq_hz;
  u32 spread_bp;
  enum clk_ssc_method method;
};

struct clk_ops {
  int  (*prepare) (struct clk_hw * hw);
  void (*unprepare) (struct clk_hw * hw);
  int  (*is_prepared) (struct clk_hw * hw);
  int  (*enable) (struct clk_hw * hw);
  void (*disable) (struct clk_hw * hw);
  int  (*is_enabled) (struct clk_hw * hw);
  unsigned long (*recalc_rate) (struct clk_hw * hw, unsigned long parent_rate);
  int  (*determine_rate) (struct clk_hw * hw, struct clk_rate_request * req);
  int  (*set_parent) (struct clk_hw * hw, u8 index);
  u8   (*get_parent) (struct clk_hw * hw);
  int  (*set_rate) (struct clk_hw * hw, unsigned long rate, unsigned long parent_rate);
  int  (*set_spread_spectrum) (struct clk_hw * hw, const struct clk_spread_spectrum * conf);
};

struct clk_init_data {
  const char * name;
  const struct clk_ops * ops;
  const char * const * parent_names;
  const struct clk_parent_data * parent_data;
  const struct clk_hw ** parent_hws;
  u8 num_parents;
  unsigned long flags;
};

struct clk_hw {
  struct clk_core * core;
  struct clk * clk;
  const struct clk_init_data * init;
};

/* ---- the recording "core" ---- */
#define SHIM_CLK_MAX 8
struct shim_clk_rec {
  struct clk_hw * hw;
  char name[64];
  const struct clk_ops * ops;
  unsigned long flags;
  int num_parents;
  unsigned long parent_rate;   /* what clk_hw_get_rate (parent) answers */
};
static struct shim_clk_rec shim_clks[SHIM_CLK_MAX];
static int shim_nclks;
static int shim_clk_register_ret;            /* != 0: registration fails with it */
static struct clk_hw shim_parent_hw;         /* the one parent every clock has */
static unsigned long shim_parent_rate;

static inline struct shim_clk_rec * shim_clk_find (const struct clk_hw * hw)
{
  int i;
  for (i = 0; i < shim_nclks; i++)
    if (shim_clks[i].hw == hw)
      return &shim_clks[i];
  return NULL;
}

static inline int clk_hw_register (struct device * dev, struct clk_hw * hw)
{
  (void) dev;
  if (shim_clk_register_ret)
    return shim_clk_register_ret;
  if (shim_nclks >= SHIM_CLK_MAX || !hw->init)
    return -ENOMEM;
  struct shim_clk_rec * r = &shim_clks[shim_nclks++];
  r->hw = hw;
  snprintf (r->name, sizeof r->name, "%s", hw->init->name ? hw->init->name : "");
  r->ops = hw->init->ops;
  r->flags = hw->init->flags;
  r->num_parents = hw->init->num_parents;
  hw->init = NULL;
  return 0;
}

static inline const char * clk_hw_get_name (const struct clk_hw * hw)
{
  struct shim_clk_rec * r = shim_clk_find (hw);
  return r ? r->name : "?";
}
static inline struct clk_hw * clk_hw_get_parent (const struct clk_hw * hw)
{
  (void) hw;
  return &shim_parent_hw;
}
static inline unsigned long clk_hw_get_rate (const struct clk_hw * hw)
{
  return hw == &shim_parent_hw ? shim_parent_rate : 0;
}

/* generic helpers referenced by drivers/clk/imx/clk.h inline wrappers */
#define clk_hw_register_fixed_rate(...)   ((struct clk_hw *) NULL)
#define clk_hw_register_fixed_factor(...) ((struct clk_hw *) NULL)
#define clk_hw_register_divider(...)      ((struct clk_hw *) NULL)
#define clk_hw_register_gate(...)         ((struct clk_hw *) NULL)
#define clk_hw_register_mux(...)          ((struct clk_hw *) NULL)

#endif
