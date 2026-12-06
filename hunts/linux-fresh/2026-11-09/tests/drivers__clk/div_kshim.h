/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Userspace stand-ins for the kernel headers that drivers/clk/clk-divider.c,
** drivers/clk/clk-fractional-divider.c and lib/math/rational.c include.
** Every shim_div/linux/<x>.h includes only this file.  Written from the
** kernel's documented semantics, not copied; the arithmetic helpers keep the
** kernel's exact x86-64 behaviour (do_div takes a 32-bit divisor, abs() of an
** unsigned long is computed as a signed long, __roundup_pow_of_two is a raw
** 1UL << fls_long(n - 1)) because the code under test depends on it.
** 64-bit only (BITS_PER_LONG == 64). */
#ifndef DIV_KSHIM_H
#define DIV_KSHIM_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <errno.h>
#include <stdio.h>
#include "hegel_c.h"

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t  s32;
typedef int64_t  s64;
typedef uint32_t __u32;
typedef unsigned int gfp_t;

#define BITS_PER_LONG 64
#define __iomem
#define __must_check
#define __init
#define __acquire(x) ((void)0)
#define __release(x) ((void)0)
#define GFP_KERNEL 0u

#define BIT(nr) (1UL << (nr))
#define GENMASK(h, l) \
  (((~0UL) - (1UL << (l)) + 1) & (~0UL >> (BITS_PER_LONG - 1 - (h))))

#define container_of(ptr, type, member) \
  ((type *) ((char *) (ptr) - offsetof (type, member)))

#define EXPORT_SYMBOL(sym)     extern int div_shim_export_unused
#define EXPORT_SYMBOL_GPL(sym) extern int div_shim_export_unused
#define MODULE_DESCRIPTION(s)  extern int div_shim_export_unused
#define MODULE_LICENSE(s)      extern int div_shim_export_unused

#define pr_warn(...) fprintf (stderr, __VA_ARGS__)

/* ---- WARN: counted and noted; each test decides whether a WARN is a bug ---- */
static int div_warn_count;
static hegel_testcase *div_tc;
#define WARN(cond, ...) ({                                          \
  int __w = !!(cond);                                               \
  if (__w) {                                                        \
    char __wb[256];                                                 \
    snprintf (__wb, sizeof __wb, "WARN: " __VA_ARGS__);             \
    div_warn_count++;                                               \
    if (div_tc) hegel_note (div_tc, __wb);                          \
  }                                                                 \
  __w; })
#define WARN_ON(cond) WARN (cond, "%s", #cond)

/* ---- errors ---- */
#define MAX_ERRNO 4095
static inline void *ERR_PTR (long e) { return (void *) e; }
static inline long PTR_ERR (const void *p) { return (long) p; }
static inline bool IS_ERR (const void *p)
{ return (unsigned long) p >= (unsigned long) -MAX_ERRNO; }
static inline void *ERR_CAST (const void *p) { return (void *) p; }

/* ---- minmax / overflow ---- */
#define min(a, b) ({ __typeof__ (a) _ma = (a); __typeof__ (b) _mb = (b); _ma < _mb ? _ma : _mb; })
#define max(a, b) ({ __typeof__ (a) _xa = (a); __typeof__ (b) _xb = (b); _xa > _xb ? _xa : _xb; })
#define min_t(t, a, b) ({ t _ta = (a); t _tb = (b); _ta < _tb ? _ta : _tb; })
#define max_t(t, a, b) ({ t _ta = (a); t _tb = (b); _ta > _tb ? _ta : _tb; })
#define check_mul_overflow(a, b, d) __builtin_mul_overflow (a, b, d)

/* ---- math: the kernel's semantics on 64-bit ---- */
/* do_div: 64-bit dividend, divisor truncated to uint32_t (asm-generic/div64.h). */
#define do_div(n, base) ({                                \
  uint32_t __dbase = (base);                              \
  uint32_t __drem = ((uint64_t) (n)) % __dbase;           \
  (n) = ((uint64_t) (n)) / __dbase;                       \
  __drem; })
#define DIV_ROUND_DOWN_ULL(ll, d) \
  ({ unsigned long long _dtmp = (ll); do_div (_dtmp, d); _dtmp; })
#define DIV_ROUND_UP_ULL(ll, d) \
  DIV_ROUND_DOWN_ULL ((unsigned long long) (ll) + (d) - 1, (d))
#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))
/* abs(): the kernel's abs() treats an unsigned long as signed long.  Only
** unsigned long / long arguments occur in the files under test. */
#undef abs
#define abs(x) ({ long __ax = (long) (x); __ax < 0 ? -__ax : __ax; })

struct u32_fract { __u32 numerator; __u32 denominator; };

/* ---- bitops / log2 ---- */
static inline unsigned int fls_long (unsigned long l)
{ return l ? 64 - __builtin_clzl (l) : 0; }
static inline unsigned long __ffs (unsigned long w) { return __builtin_ctzl (w); }
static inline bool is_power_of_2 (unsigned long n) { return n != 0 && ((n & (n - 1)) == 0); }
static inline unsigned long __roundup_pow_of_two (unsigned long n)
{ return 1UL << fls_long (n - 1); }
static inline unsigned long __rounddown_pow_of_two (unsigned long n)
{ return 1UL << (fls_long (n) - 1); }

/* ---- locks ---- */
typedef struct { int unused; } spinlock_t;
#define spin_lock_irqsave(l, f)      do { (void) (l); (f) = 0; } while (0)
#define spin_unlock_irqrestore(l, f) do { (void) (l); (void) (f); } while (0)

/* ---- MMIO on a fake register (plain memory) ---- */
static inline u32 readl (const volatile void __iomem *a) { return *(const volatile u32 *) a; }
static inline void writel (u32 v, volatile void __iomem *a) { *(volatile u32 *) a = v; }
static inline u32 ioread32be (const volatile void __iomem *a)
{ return __builtin_bswap32 (*(const volatile u32 *) a); }
static inline void iowrite32be (u32 v, volatile void __iomem *a)
{ *(volatile u32 *) a = __builtin_bswap32 (v); }

/* ---- allocation / devres ---- */
#define kzalloc_obj(P, ...) ((__typeof__ (P) *) calloc (1, sizeof (P)))
#define kfree(p) free ((void *) (p))
struct device;
struct device_node;
typedef void (*dr_release_t) (struct device *dev, void *res);
static inline void *devres_alloc (dr_release_t r, size_t sz, gfp_t g)
{ (void) r; (void) g; return calloc (1, sz); }
static inline void devres_add (struct device *dev, void *res) { (void) dev; (void) res; }
static inline void devres_free (void *res) { free (res); }

/* ---- clk framework (provider side), as clk-provider.h ---- */
#define CLK_SET_RATE_PARENT BIT(2)

struct clk;
struct clk_core;
struct clk_parent_data;
struct clk_rate_request;
struct dentry;

/* struct clk_hw: the kernel's three fields, plus the harness's model of the
** framework (flags returned by clk_hw_get_flags, a round_rate model). */
struct clk_hw {
  struct clk_core *core;
  struct clk *clk;
  const struct clk_init_data *init;
  unsigned long shim_flags;
  unsigned long (*shim_round) (const struct clk_hw *hw, unsigned long rate);
  const char *shim_name;
};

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
  void (*debug_init) (struct clk_hw *hw, struct dentry *dentry);
};

struct clk_init_data {
  const char *name;
  const struct clk_ops *ops;
  const char * const *parent_names;
  const struct clk_parent_data *parent_data;
  const struct clk_hw **parent_hws;
  u8 num_parents;
  unsigned long flags;
};

static inline unsigned long clk_hw_get_flags (const struct clk_hw *hw) { return hw->shim_flags; }
static inline const char *clk_hw_get_name (const struct clk_hw *hw)
{ return hw && hw->shim_name ? hw->shim_name : "div"; }
static inline unsigned long clk_hw_round_rate (const struct clk_hw *hw, unsigned long rate)
{ return hw && hw->shim_round ? hw->shim_round (hw, rate) : rate; }
#define clk_hw_can_set_rate_parent(hw) (clk_hw_get_flags ((hw)) & CLK_SET_RATE_PARENT)
static inline int clk_hw_register (struct device *dev, struct clk_hw *hw)
{ (void) dev; hw->init = NULL; return 0; }
static inline void clk_hw_unregister (struct clk_hw *hw) { (void) hw; }
static inline void clk_unregister (struct clk *clk) { (void) clk; }
static inline struct clk_hw *__clk_get_hw (struct clk *clk) { (void) clk; return NULL; }

struct clk_div_table {
  unsigned int val;
  unsigned int div;
};

struct clk_divider {
  struct clk_hw hw;
  void __iomem *reg;
  u8 shift;
  u8 width;
  u16 flags;
  const struct clk_div_table *table;
  spinlock_t *lock;
};

#define clk_div_mask(width) GENMASK ((width) - 1, 0)
#define to_clk_divider(_hw) container_of (_hw, struct clk_divider, hw)

#define CLK_DIVIDER_ONE_BASED     BIT(0)
#define CLK_DIVIDER_POWER_OF_TWO  BIT(1)
#define CLK_DIVIDER_ALLOW_ZERO    BIT(2)
#define CLK_DIVIDER_HIWORD_MASK   BIT(3)
#define CLK_DIVIDER_ROUND_CLOSEST BIT(4)
#define CLK_DIVIDER_READ_ONLY     BIT(5)
#define CLK_DIVIDER_MAX_AT_ZERO   BIT(6)
#define CLK_DIVIDER_BIG_ENDIAN    BIT(7)
#define CLK_DIVIDER_EVEN_INTEGERS BIT(8)

struct clk_fractional_divider {
  struct clk_hw hw;
  void __iomem *reg;
  u8 mshift;
  u8 mwidth;
  u8 nshift;
  u8 nwidth;
  u8 flags;
  void (*approximation) (struct clk_hw *hw, unsigned long rate, unsigned long *parent_rate,
                         unsigned long *m, unsigned long *n);
  spinlock_t *lock;
};

#define to_clk_fd(_hw) container_of (_hw, struct clk_fractional_divider, hw)

#define CLK_FRAC_DIVIDER_ZERO_BASED      BIT(0)
#define CLK_FRAC_DIVIDER_BIG_ENDIAN      BIT(1)
#define CLK_FRAC_DIVIDER_POWER_OF_TWO_PS BIT(2)

/* lib/math/rational.c */
void rational_best_approximation (unsigned long given_numerator, unsigned long given_denominator,
                                  unsigned long max_numerator, unsigned long max_denominator,
                                  unsigned long *best_numerator, unsigned long *best_denominator);

#endif /* DIV_KSHIM_H */
