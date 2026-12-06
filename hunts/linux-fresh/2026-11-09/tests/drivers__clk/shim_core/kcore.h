/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-ins for what drivers/clk/clk-{mux,gate,multiplier,
** fixed-factor}.c need from the kernel, written from the documented
** semantics (include/linux/clk-provider.h, bitops, math).  Struct layouts
** are ours except the fields the basic clock types use; flag values follow
** clk-provider.h so drivers and tests agree.  The clk core is a model:
** struct clk_hw carries its flags, parent count, parent and a parent
** round-rate function the test sets (clk_hw_round_rate calls it).
** Registers are plain memory (readl/writel), big-endian access byte-swaps.
** A WARN reached from the code under test fails the case. */
#ifndef KCORE_H
#define KCORE_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>

#include "hegel_c.h"

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t  s32;
typedef int64_t  s64;

#define __iomem
#define __init
#define __force
#define __must_check
#define __acquire(x) ((void) 0)
#define __release(x) ((void) 0)
#define EXPORT_SYMBOL_GPL(x)
#define EXPORT_SYMBOL(x)
#define MODULE_DEVICE_TABLE(a, b)
#define GFP_KERNEL 0
#define pr_err(...) ((void) 0)
#define pr_warn(...) ((void) 0)

#ifndef container_of
#define container_of(ptr, type, member) \
  ((type *) (void *) ((char *) (ptr) - offsetof (type, member)))
#endif
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))

static inline void kc_warn (const char * file, int line, const char * what)
{
  char origin[256], msg[512];
  snprintf (origin, sizeof origin, "WARN at %s:%d", file, line);
  snprintf (msg, sizeof msg, "kernel WARN reached: %s (%s:%d)", what, file, line);
  hegel_fail_with_origin (origin, msg);
}
#define WARN_ON(x) ({ int __c = !!(x); if (__c) kc_warn (__FILE__, __LINE__, #x); __c; })
#define WARN_ON_ONCE(x) WARN_ON (x)

/* ---- bits and math (include/linux/bits.h, math.h, div64.h) ---- */
#define BITS_PER_LONG 64
#define BIT(nr) (1UL << (nr))
#define GENMASK(h, l) (((~0UL) << (l)) & (~0UL >> (BITS_PER_LONG - 1 - (h))))
#define ffs(x) __builtin_ffs ((int) (x))
static inline int kc_fls (unsigned int x) { return x ? 32 - __builtin_clz (x) : 0; }
#define fls(x) kc_fls ((unsigned int) (x))
/* Unsigned operands only here (all callers pass unsigned long). */
#define DIV_ROUND_CLOSEST(x, d) (((x) + ((d) / 2)) / (d))
/* The kernel's abs() takes the signed type of the operand's width, so
** abs(a - b) on unsigned longs is the distance while it is < LONG_MAX. */
#define abs(x) ({ long long __x = (long long) (x); __x < 0 ? -__x : __x; })
#define do_div(n, base) ({ u32 __b = (base); u32 __r = (u32) ((n) % __b); (n) /= __b; __r; })

/* ---- errors, memory ---- */
#define MAX_ERRNO 4095
static inline void * ERR_PTR (long e) { return (void *) e; }
static inline long PTR_ERR (const void * p) { return (long) p; }
static inline bool IS_ERR (const void * p) { return (unsigned long) p >= (unsigned long) -MAX_ERRNO; }
static inline void * ERR_CAST (const void * p) { return (void *) p; }
#define kzalloc_obj(P, ...) calloc (1, sizeof (P))
#define kmalloc_obj(P, ...) malloc (sizeof (P))
#define kfree(p) free (p)
struct device;
struct device_node;
static inline void * devres_alloc (void (*release) (struct device *, void *), size_t size, int gfp)
{
  (void) release; (void) gfp;
  return calloc (1, size);
}
static inline void devres_add (struct device * dev, void * res) { (void) dev; (void) res; }
static inline void devres_free (void * res) { free (res); }

/* ---- locks ---- */
typedef struct { int held; } spinlock_t;
#define spin_lock_irqsave(l, f)      do { (l)->held = 1; (f) = 0; } while (0)
#define spin_unlock_irqrestore(l, f) do { (l)->held = 0; (void) (f); } while (0)

/* ---- MMIO on plain memory ---- */
static inline u32 readl (const volatile void * a) { return *(const volatile u32 *) a; }
static inline void writel (u32 v, volatile void * a) { *(volatile u32 *) a = v; }
static inline u32 ioread32be (const volatile void * a)
{
  return __builtin_bswap32 (*(const volatile u32 *) a);
}
static inline void iowrite32be (u32 v, volatile void * a)
{
  *(volatile u32 *) a = __builtin_bswap32 (v);
}

/* ---- the clk provider API (a model of the core) ---- */
#define CLK_SET_RATE_GATE    BIT(0)
#define CLK_SET_PARENT_GATE  BIT(1)
#define CLK_SET_RATE_PARENT  BIT(2)

struct clk;
struct clk_hw;
struct clk_rate_request {
  struct clk_core * core;
  unsigned long     rate;
  unsigned long     min_rate;
  unsigned long     max_rate;
  unsigned long     best_parent_rate;
  struct clk_hw *   best_parent_hw;
};
struct clk_ops {
  int           (*prepare) (struct clk_hw *);
  void          (*unprepare) (struct clk_hw *);
  int           (*enable) (struct clk_hw *);
  void          (*disable) (struct clk_hw *);
  int           (*is_enabled) (struct clk_hw *);
  unsigned long (*recalc_rate) (struct clk_hw *, unsigned long);
  int           (*determine_rate) (struct clk_hw *, struct clk_rate_request *);
  int           (*set_parent) (struct clk_hw *, u8);
  u8            (*get_parent) (struct clk_hw *);
  int           (*set_rate) (struct clk_hw *, unsigned long, unsigned long);
  unsigned long (*recalc_accuracy) (struct clk_hw *, unsigned long);
};
struct clk_parent_data {
  const struct clk_hw * hw;
  const char *          fw_name;
  const char *          name;
  int                   index;
};
struct clk_init_data {
  const char *                   name;
  const struct clk_ops *         ops;
  const char * const *           parent_names;
  const struct clk_parent_data * parent_data;
  const struct clk_hw **         parent_hws;
  u8                             num_parents;
  unsigned long                  flags;
};
struct clk_hw {
  struct clk_core *            core;
  struct clk *                 clk;
  const struct clk_init_data * init;
  /* the model */
  unsigned long                kc_flags;
  unsigned int                 kc_num_parents;
  struct clk_hw *              kc_parent;
  unsigned long (*kc_round) (struct clk_hw * self, unsigned long rate);
  int                          kc_registered;
};

static inline unsigned int clk_hw_get_num_parents (const struct clk_hw * hw)
{
  return hw->kc_num_parents;
}
static inline unsigned long clk_hw_get_flags (const struct clk_hw * hw) { return hw->kc_flags; }
static inline struct clk_hw * clk_hw_get_parent (const struct clk_hw * hw) { return hw->kc_parent; }
static inline unsigned long clk_hw_round_rate (struct clk_hw * hw, unsigned long rate)
{
  if (!hw)
    return 0;
  return hw->kc_round ? hw->kc_round (hw, rate) : rate;
}
/* Registration: record it, copy the parent count from init. */
static inline int clk_hw_register (struct device * dev, struct clk_hw * hw)
{
  (void) dev;
  hw->kc_registered = 1;
  hw->kc_parent = NULL;           /* kmalloc'ed hws (fixed-factor) arrive uninitialised */
  hw->kc_round = NULL;
  hw->core = NULL;
  hw->clk = NULL;
  hw->kc_num_parents = hw->init->num_parents;
  hw->kc_flags = hw->init->flags;
  return 0;
}
static inline int of_clk_hw_register (struct device_node * np, struct clk_hw * hw)
{
  return clk_hw_register (NULL, hw);
}
static inline void clk_hw_unregister (struct clk_hw * hw) { hw->kc_registered = 0; }
static inline void clk_unregister (struct clk * clk) { (void) clk; }
static inline struct clk_hw * __clk_get_hw (struct clk * clk) { (void) clk; return NULL; }
/* clk.c's helper (not under test here): accept the request as is. */
static inline int clk_mux_determine_rate_flags (struct clk_hw * hw, struct clk_rate_request * req,
                                                unsigned long flags)
{
  (void) hw; (void) req; (void) flags;
  return 0;
}

/* ---- the basic clock types (fields as in clk-provider.h) ---- */
struct clk_gate {
  struct clk_hw  hw;
  void __iomem * reg;
  u8             bit_idx;
  u8             flags;
  spinlock_t *   lock;
};
#define to_clk_gate(_hw) container_of (_hw, struct clk_gate, hw)
#define CLK_GATE_SET_TO_DISABLE  BIT(0)
#define CLK_GATE_HIWORD_MASK     BIT(1)
#define CLK_GATE_BIG_ENDIAN      BIT(2)
#define clk_hw_register_gate(dev, name, parent_name, flags, reg, bit_idx, clk_gate_flags, lock) \
  __clk_hw_register_gate ((dev), NULL, (name), (parent_name), NULL, NULL, (flags), (reg), \
                          (bit_idx), (clk_gate_flags), (lock))
struct clk_hw * __clk_hw_register_gate (struct device * dev, struct device_node * np,
                                        const char * name, const char * parent_name,
                                        const struct clk_hw * parent_hw,
                                        const struct clk_parent_data * parent_data,
                                        unsigned long flags, void __iomem * reg, u8 bit_idx,
                                        u8 clk_gate_flags, spinlock_t * lock);

struct clk_mux {
  struct clk_hw  hw;
  void __iomem * reg;
  const u32 *    table;
  u32            mask;
  u8             shift;
  u8             flags;
  spinlock_t *   lock;
};
#define to_clk_mux(_hw) container_of (_hw, struct clk_mux, hw)
#define CLK_MUX_INDEX_ONE      BIT(0)
#define CLK_MUX_INDEX_BIT      BIT(1)
#define CLK_MUX_HIWORD_MASK    BIT(2)
#define CLK_MUX_READ_ONLY      BIT(3)
#define CLK_MUX_ROUND_CLOSEST  BIT(4)
#define CLK_MUX_BIG_ENDIAN     BIT(5)
struct clk_hw * __clk_hw_register_mux (struct device * dev, struct device_node * np,
                                       const char * name, u8 num_parents,
                                       const char * const * parent_names,
                                       const struct clk_hw ** parent_hws,
                                       const struct clk_parent_data * parent_data,
                                       unsigned long flags, void __iomem * reg, u8 shift,
                                       u32 mask, u8 clk_mux_flags, const u32 * table,
                                       spinlock_t * lock);
#define clk_hw_register_mux_table(dev, name, parent_names, num_parents, flags, reg, shift, \
                                  mask, clk_mux_flags, table, lock) \
  __clk_hw_register_mux ((dev), NULL, (name), (num_parents), (parent_names), NULL, NULL, \
                         (flags), (reg), (shift), (mask), (clk_mux_flags), (table), (lock))

struct clk_multiplier {
  struct clk_hw  hw;
  void __iomem * reg;
  u8             shift;
  u8             width;
  u8             flags;
  spinlock_t *   lock;
};
#define to_clk_multiplier(_hw) container_of (_hw, struct clk_multiplier, hw)
#define CLK_MULTIPLIER_ZERO_BYPASS    BIT(0)
#define CLK_MULTIPLIER_ROUND_CLOSEST  BIT(1)
#define CLK_MULTIPLIER_BIG_ENDIAN     BIT(2)

struct clk_fixed_factor {
  struct clk_hw hw;
  unsigned int  mult;
  unsigned int  div;
  unsigned long acc;
  unsigned int  flags;
};
#define CLK_FIXED_FACTOR_FIXED_ACCURACY BIT(0)
#define to_clk_fixed_factor(_hw) container_of (_hw, struct clk_fixed_factor, hw)
struct clk_hw * __clk_hw_register_fixed_factor (struct device * dev, struct device_node * np,
                                                const char * name, const char * parent_name,
                                                const struct clk_hw * parent_hw,
                                                const struct clk_parent_data * pdata,
                                                unsigned long flags, unsigned int mult,
                                                unsigned int div, unsigned long acc,
                                                unsigned int fixflags, bool devm);
#define clk_hw_register_fixed_factor(dev, name, parent_name, flags, mult, div) \
  __clk_hw_register_fixed_factor ((dev), NULL, (name), (parent_name), NULL, NULL, (flags), \
                                  (mult), (div), 0, 0, false)

#endif
