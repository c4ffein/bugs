/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Stand-in for <linux/clk-provider.h>: the types the SPEAr synthesizers use
** and the registration API, implemented by spear_fw.h as a small clock
** registry (names, parents, rates computed through the tree). */
#ifndef SHIM_LINUX_CLK_PROVIDER_H
#define SHIM_LINUX_CLK_PROVIDER_H
#include "types.h"
#include "spinlock_types.h"

struct device;
struct clk;
struct clk_hw;

#define CLK_SET_RATE_GATE        BIT (0)
#define CLK_SET_PARENT_GATE      BIT (1)
#define CLK_SET_RATE_PARENT      BIT (2)
#define CLK_IGNORE_UNUSED        BIT (3)
#define CLK_GET_RATE_NOCACHE     BIT (6)
#define CLK_SET_RATE_NO_REPARENT BIT (7)

struct clk_rate_request {
  struct clk_core *core;
  unsigned long rate;
  unsigned long min_rate;
  unsigned long max_rate;
  unsigned long best_parent_rate;
  struct clk_hw *best_parent_hw;
};

struct clk_ops {
  unsigned long (*recalc_rate) (struct clk_hw *hw, unsigned long parent_rate);
  int (*determine_rate) (struct clk_hw *hw, struct clk_rate_request *req);
  int (*set_rate) (struct clk_hw *hw, unsigned long rate, unsigned long parent_rate);
};

struct clk_init_data {
  const char *name;
  const struct clk_ops *ops;
  const char * const *parent_names;
  u8 num_parents;
  unsigned long flags;
};

struct clk_hw {
  struct clk *clk;
  const struct clk_init_data *init;
};

struct clk *clk_register (struct device *dev, struct clk_hw *hw);
void clk_unregister (struct clk *clk);
struct clk_hw *clk_hw_get_parent (const struct clk_hw *hw);
unsigned long clk_hw_get_rate (const struct clk_hw *hw);

struct clk *clk_register_fixed_rate (struct device *dev, const char *name,
                                     const char *parent_name, unsigned long flags,
                                     unsigned long fixed_rate);
struct clk *clk_register_fixed_factor (struct device *dev, const char *name,
                                       const char *parent_name, unsigned long flags,
                                       unsigned int mult, unsigned int div);
struct clk *clk_register_gate (struct device *dev, const char *name,
                               const char *parent_name, unsigned long flags,
                               void __iomem *reg, u8 bit_idx, u8 clk_gate_flags,
                               spinlock_t *lock);
struct clk *clk_register_mux (struct device *dev, const char *name,
                              const char * const *parent_names, u8 num_parents,
                              unsigned long flags, void __iomem *reg, u8 shift,
                              u8 width, u8 clk_mux_flags, spinlock_t *lock);
struct clk *clk_register_divider (struct device *dev, const char *name,
                                  const char *parent_name, unsigned long flags,
                                  void __iomem *reg, u8 shift, u8 width,
                                  u8 clk_divider_flags, spinlock_t *lock);
#endif
