/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Minimal userspace stand-in for the kernel headers the I2C clock-chip
** drivers (clk-si544.c, clk-si514.c, clk-si570.c, clk-cs2000-cp.c) include.
** Every shim_drv/linux/*.h and asm/*.h just includes this file.
** Deliberately NOT shimmed: linux/errno.h and linux/limits.h (glibc's own
** <errno.h> / <limits.h> include them, a shim there would hijack libc).
** regmap is a fake 8-bit register array, see drv_fake_regmap below. */
#ifndef DRV_KERNEL_H
#define DRV_KERNEL_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include "hegel_c.h"

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;
typedef unsigned long kernel_ulong_t;
typedef unsigned int gfp_t;

#ifndef EPROBE_DEFER
#define EPROBE_DEFER 517
#endif

#define __maybe_unused __attribute__((unused))
#define BIT(n) (1UL << (n))
#define BIT_ULL(n) (1ULL << (n))
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#define container_of(ptr, type, member) \
  ((type *)((char *)(ptr) - offsetof (type, member)))
#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))
#define DIV_ROUND_CLOSEST(x, d) (((x) + ((d) / 2)) / (d))

/* The kernel's abs() is type-generic (long / long long safe); libc's is int
** only, which would silently truncate the drivers' long / u64 deltas. */
#undef abs
#define abs(x) ({ long long __drv_x = (long long)(x); __drv_x < 0 ? -__drv_x : __drv_x; })

/* WARN_ON reached by a valid input is a finding. */
#define WARN_ON(c) ({ int __drv_c = !!(c); if (__drv_c) hegel_fail ("WARN_ON hit"); __drv_c; })
#define WARN(c, ...) WARN_ON (c)
#define BUG_ON(c) do { if (c) abort (); } while (0)

/* ---- math64 / div64 ---- */
#define do_div(n, base) ({ \
    uint32_t __drv_base = (base); \
    uint32_t __drv_rem = (uint32_t)((n) % __drv_base); \
    (n) = (n) / __drv_base; \
    __drv_rem; })
static inline u64 div_u64 (u64 a, u32 b) { return a / b; }
static inline u64 div64_u64 (u64 a, u64 b) { return a / b; }
static inline s64 div_s64 (s64 a, s32 b) { return a / b; }
static inline s64 div64_s64 (s64 a, s64 b) { return a / b; }
static inline u64 div_u64_rem (u64 a, u32 b, u32 *r) { *r = a % b; return a / b; }

/* ---- err ---- */
#define MAX_ERRNO 4095
#define IS_ERR_VALUE(x) ((unsigned long)(void *)(x) >= (unsigned long)-MAX_ERRNO)
static inline void *ERR_PTR (long e) { return (void *)e; }
static inline long PTR_ERR (const void *p) { return (long)p; }
static inline bool IS_ERR (const void *p) { return IS_ERR_VALUE (p); }

/* ---- delay ---- */
#define usleep_range(a, b) do { } while (0)
#define udelay(a) do { } while (0)
#define msleep(a) do { } while (0)

/* ---- module ---- */
#define MODULE_AUTHOR(x) extern int __drv_module_dummy
#define MODULE_DESCRIPTION(x) extern int __drv_module_dummy
#define MODULE_LICENSE(x) extern int __drv_module_dummy
#define MODULE_DEVICE_TABLE(t, n) extern int __drv_module_dummy
#define EXPORT_SYMBOL(x) extern int __drv_module_dummy
#define EXPORT_SYMBOL_GPL(x) extern int __drv_module_dummy

/* ---- device / of ---- */
struct device_node { const char *name; };
struct device { struct device_node *of_node; void *driver_data; };
struct dev_pm_ops { int (*resume_late)(struct device *); int (*suspend_late)(struct device *); };
#define SET_LATE_SYSTEM_SLEEP_PM_OPS(s, r) .suspend_late = (s), .resume_late = (r),
struct of_device_id { const char *compatible; const void *data; };
struct device_driver {
  const char *name;
  const struct of_device_id *of_match_table;
  const struct dev_pm_ops *pm;
};
#define dev_err(dev, ...) ((void)(dev))
#define dev_warn(dev, ...) ((void)(dev))
#define dev_info(dev, ...) ((void)(dev))
#define dev_dbg(dev, ...) ((void)(dev))
static inline void *dev_get_drvdata (const struct device *d) { return d->driver_data; }
static inline int of_property_read_string (const struct device_node *n, const char *p,
                                           const char **out) { return -EINVAL; }
static inline int of_property_read_u32 (const struct device_node *n, const char *p,
                                        u32 *out) { return -EINVAL; }
static inline bool of_property_read_bool (const struct device_node *n, const char *p)
{ return false; }

/* ---- slab ---- */
#define GFP_KERNEL 0
#define kzalloc(sz, gfp) calloc (1, (sz))
#define kmalloc(sz, gfp) malloc (sz)
#define kfree(p) free (p)
#define devm_kzalloc(dev, sz, gfp) calloc (1, (sz))
#define devm_kzalloc_obj(dev, P, ...) calloc (1, sizeof (P))

/* ---- regmap: a fake 8-bit register file ---- */
enum regcache_type { REGCACHE_NONE, REGCACHE_RBTREE, REGCACHE_FLAT, REGCACHE_MAPLE };
struct regmap_config {
  int reg_bits;
  int val_bits;
  enum regcache_type cache_type;
  unsigned int max_register;
  bool (*writeable_reg)(struct device *dev, unsigned int reg);
  bool (*readable_reg)(struct device *dev, unsigned int reg);
  bool (*volatile_reg)(struct device *dev, unsigned int reg);
};
struct regmap { u8 regs[256]; unsigned int nwrites; };
static struct regmap drv_fake_regmap;

static inline int regmap_read (struct regmap *m, unsigned int reg, unsigned int *val)
{
  if (reg >= 256) return -EINVAL;
  *val = m->regs[reg];
  return 0;
}
static inline int regmap_write (struct regmap *m, unsigned int reg, unsigned int val)
{
  if (reg >= 256) return -EINVAL;
  m->regs[reg] = (u8)val;
  m->nwrites++;
  return 0;
}
static inline int regmap_update_bits (struct regmap *m, unsigned int reg, unsigned int mask,
                                      unsigned int val)
{
  if (reg >= 256) return -EINVAL;
  m->regs[reg] = (u8)((m->regs[reg] & ~mask) | (val & mask));
  m->nwrites++;
  return 0;
}
static inline int regmap_bulk_read (struct regmap *m, unsigned int reg, void *val, size_t n)
{
  if (reg + n > 256) return -EINVAL;
  memcpy (val, &m->regs[reg], n);
  return 0;
}
static inline int regmap_bulk_write (struct regmap *m, unsigned int reg, const void *val,
                                     size_t n)
{
  if (reg + n > 256) return -EINVAL;
  memcpy (&m->regs[reg], val, n);
  m->nwrites++;
  return 0;
}

/* ---- clk / clk-provider ---- */
struct clk { unsigned long rate; const char *name; };
struct clk_hw;
struct clk_rate_request {
  void *core;
  unsigned long rate;
  unsigned long min_rate;
  unsigned long max_rate;
  unsigned long best_parent_rate;
  struct clk_hw *best_parent_hw;
};
struct clk_ops {
  int (*prepare)(struct clk_hw *hw);
  void (*unprepare)(struct clk_hw *hw);
  int (*is_prepared)(struct clk_hw *hw);
  int (*enable)(struct clk_hw *hw);
  void (*disable)(struct clk_hw *hw);
  int (*is_enabled)(struct clk_hw *hw);
  unsigned long (*recalc_rate)(struct clk_hw *hw, unsigned long parent_rate);
  int (*determine_rate)(struct clk_hw *hw, struct clk_rate_request *req);
  int (*set_parent)(struct clk_hw *hw, u8 index);
  u8 (*get_parent)(struct clk_hw *hw);
  int (*set_rate)(struct clk_hw *hw, unsigned long rate, unsigned long parent_rate);
};
struct clk_init_data {
  const char *name;
  const struct clk_ops *ops;
  const char * const *parent_names;
  u8 num_parents;
  unsigned long flags;
};
struct clk_hw { struct clk *clk; const struct clk_init_data *init; };
#define CLK_SET_RATE_GATE BIT(0)
#define CLK_SET_RATE_PARENT BIT(2)
static inline int devm_clk_hw_register (struct device *d, struct clk_hw *hw) { return 0; }
static inline int clk_hw_register (struct device *d, struct clk_hw *hw) { return 0; }
static inline void clk_hw_unregister (struct clk_hw *hw) { }
static inline struct clk_hw *of_clk_hw_simple_get (void *spec, void *data) { return data; }
static inline int devm_of_clk_add_hw_provider (struct device *d, void *get, void *data)
{ return 0; }
static inline int of_clk_add_hw_provider (struct device_node *n, void *get, void *data)
{ return 0; }
static inline void of_clk_del_provider (struct device_node *n) { }
static inline const char *__clk_get_name (const struct clk *c) { return c ? c->name : NULL; }
static inline struct clk *devm_clk_get (struct device *d, const char *id)
{ return ERR_PTR (-ENOENT); }
static inline unsigned long clk_get_rate (struct clk *c) { return c ? c->rate : 0; }
static inline int clk_set_rate (struct clk *c, unsigned long r) { return 0; }

/* ---- i2c ---- */
struct i2c_client { struct device dev; const void *match_data; };
struct i2c_device_id { const char *name; kernel_ulong_t driver_data; };
struct i2c_driver {
  struct device_driver driver;
  int (*probe)(struct i2c_client *client);
  void (*remove)(struct i2c_client *client);
  const struct i2c_device_id *id_table;
};
static inline const void *i2c_get_match_data (const struct i2c_client *c)
{ return c->match_data; }
static inline void i2c_set_clientdata (struct i2c_client *c, void *d) { c->dev.driver_data = d; }
static inline void *i2c_get_clientdata (const struct i2c_client *c) { return c->dev.driver_data; }
static inline struct regmap *devm_regmap_init_i2c (struct i2c_client *c,
                                                   const struct regmap_config *cfg)
{ return &drv_fake_regmap; }
#define module_i2c_driver(d) \
  static void *const __drv_ref_##d __attribute__((unused)) = &d

#endif
