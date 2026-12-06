/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Minimal userspace stand-ins for the kernel headers that
** drivers/clk/cix/clk-sky1-audss.c, drivers/clk/clk-mux.c and
** drivers/clk/clk-divider.c include.  Every <linux/...> header those files
** name is a one-line file in shim/linux/ that includes this one.
**
** Types are declared here (field names as the kernel's, our own layout);
** the fake framework (regmap, devres, pm_runtime, clk consumer API,
** composite registration) is DEFINED in sky1_harness.h, after the kernel
** .c files are included, because it needs to see the driver's statics. */
#ifndef HSHIM_KSHIM_H
#define HSHIM_KSHIM_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <limits.h>
#include <errno.h>

/* ---- basic types ---- */
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t  s32;
typedef int64_t  s64;
typedef unsigned int gfp_t;

#define __iomem
#define __maybe_unused __attribute__((unused))
#define __acquire(x) ((void) 0)
#define __release(x) ((void) 0)
#define IS_ENABLED(option) 0
#define GFP_KERNEL 0u

#ifndef EPROBE_DEFER
#define EPROBE_DEFER 517
#endif

#define BIT(nr) (1UL << (nr))
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#define container_of(ptr, type, member) \
  ((type *) ((char *) (ptr) - offsetof (type, member)))
#define min_t(type, a, b) ((type) (a) < (type) (b) ? (type) (a) : (type) (b))

/* Kernel abs(): a long/unsigned long argument is reinterpreted as signed
** long before taking the absolute value (include/linux/math.h). */
#undef abs
#define abs(x) ({ long long __hx = (long long) (x); __hx < 0 ? -__hx : __hx; })

/* DIV_ROUND_UP_ULL goes through do_div(), whose divisor is a uint32_t on
** 64-bit (asm-generic/div64.h): keep that truncation. */
static inline unsigned long long hshim_div_ull (unsigned long long n, uint32_t base)
{
  return n / base;
}
#define DIV_ROUND_UP_ULL(ll, d) \
  hshim_div_ull ((unsigned long long) (ll) + (d) - 1, (uint32_t) (d))

#define check_mul_overflow(a, b, d) __builtin_mul_overflow (a, b, d)

static inline int fls (unsigned int x) { return x ? 32 - __builtin_clz (x) : 0; }
static inline int hshim_fls_long (unsigned long x)
{
  return x ? 64 - __builtin_clzl (x) : 0;
}
static inline unsigned long __ffs (unsigned long x) { return __builtin_ctzl (x); }
static inline bool is_power_of_2 (unsigned long n) { return n != 0 && (n & (n - 1)) == 0; }
static inline unsigned long __roundup_pow_of_two (unsigned long n)
{
  return 1UL << hshim_fls_long (n - 1);
}
static inline unsigned long __rounddown_pow_of_two (unsigned long n)
{
  return 1UL << (hshim_fls_long (n) - 1);
}

/* ---- error pointers ---- */
#define MAX_ERRNO 4095
static inline void *ERR_PTR (long error) { return (void *) error; }
static inline long PTR_ERR (const void *ptr) { return (long) ptr; }
static inline bool IS_ERR (const void *ptr)
{
  return (unsigned long) ptr >= (unsigned long) -MAX_ERRNO;
}
static inline void *ERR_CAST (const void *ptr) { return (void *) ptr; }

/* ---- WARN / printk ---- */
void hshim_warn (const char *cond, const char *file, int line);
#define WARN(cond, ...) \
  ({ int __hw = !!(cond); if (__hw) hshim_warn (#cond, __FILE__, __LINE__); __hw; })
#define WARN_ON(cond) WARN (cond, "")
#define pr_err(...)  fprintf (stderr, __VA_ARGS__)
#define pr_warn(...) fprintf (stderr, __VA_ARGS__)
#define dev_err(dev, ...) do { (void) (dev); } while (0)
#define dev_err_probe(dev, err, ...) ((void) (dev), (int) (err))

/* ---- module glue ---- */
#define EXPORT_SYMBOL_GPL(sym)
#define EXPORT_SYMBOL(sym)
#define MODULE_LICENSE(x)
#define MODULE_AUTHOR(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_DEVICE_TABLE(type, name)
#define module_platform_driver(drv) \
  static struct platform_driver *hshim_driver_ref __attribute__((unused)) = &(drv)

/* ---- locks ---- */
typedef struct { int unused; } spinlock_t;
#define spin_lock_init(l) ((void) (l))
#define spin_lock_irqsave(l, f) do { (void) (l); (f) = 0; } while (0)
#define spin_unlock_irqrestore(l, f) do { (void) (l); (void) (f); } while (0)

/* ---- MMIO (only reached by the generic clk-mux/divider register paths,
** which the sky1 driver never uses: it goes through regmap) ---- */
static inline u32 readl (const volatile void *addr) { return *(const volatile u32 *) addr; }
static inline void writel (u32 v, volatile void *addr) { *(volatile u32 *) addr = v; }
static inline u32 ioread32be (const volatile void *addr) { return __builtin_bswap32 (readl (addr)); }
static inline void iowrite32be (u32 v, volatile void *addr) { writel (__builtin_bswap32 (v), addr); }

/* ---- devices, PM ---- */
struct device;
struct dev_pm_ops {
  int (*suspend) (struct device *dev);
  int (*resume) (struct device *dev);
  int (*runtime_suspend) (struct device *dev);
  int (*runtime_resume) (struct device *dev);
  int (*runtime_idle) (struct device *dev);
};
#define SET_RUNTIME_PM_OPS(s, r, i) .runtime_suspend = (s), .runtime_resume = (r), .runtime_idle = (i),
#define SET_SYSTEM_SLEEP_PM_OPS(s, r) .suspend = (s), .resume = (r),
#define pm_ptr(p) (p)

struct device_node { int unused; };
struct device {
  void *driver_data;
  struct device_node *of_node;
  /* fake runtime-PM state */
  int rpm_usage;
  int rpm_disable_depth;
  bool rpm_active;
  bool rpm_needs_force_resume;
};
struct platform_device { struct device dev; };
struct of_device_id {
  char compatible[128];
  const void *data;
};
struct platform_driver {
  int (*probe) (struct platform_device *pdev);
  struct {
    const char *name;
    bool suppress_bind_attrs;
    const struct of_device_id *of_match_table;
    const struct dev_pm_ops *pm;
  } driver;
};
static inline void platform_set_drvdata (struct platform_device *pdev, void *data)
{
  pdev->dev.driver_data = data;
}
static inline void *dev_get_drvdata (const struct device *dev) { return dev->driver_data; }

const void *device_get_match_data (const struct device *dev);
void __iomem *devm_platform_ioremap_resource (struct platform_device *pdev, unsigned int index);
int devm_add_action_or_reset (struct device *dev, void (*action) (void *), void *data);
void *hshim_devm_zalloc (struct device *dev, size_t size);
#define devm_kzalloc_obj(DEV, P, ...) ((typeof (P) *) hshim_devm_zalloc ((DEV), sizeof (P)))
#define devm_kzalloc_objs(DEV, P, COUNT, ...) \
  ((typeof (P) *) hshim_devm_zalloc ((DEV), sizeof (P) * (size_t) (COUNT)))
#define devm_kzalloc_flex(DEV, P, FAM, COUNT, ...) \
  ((typeof (P) *) hshim_devm_zalloc ((DEV), sizeof (P) + sizeof ((P).FAM[0]) * (size_t) (COUNT)))
#define kzalloc_obj(P, ...) ((typeof (P) *) calloc (1, sizeof (P)))
static inline void kfree (const void *p) { free ((void *) p); }

typedef void (*dr_release_t) (struct device *dev, void *res);
void *devres_alloc (dr_release_t release, size_t size, gfp_t gfp);
void devres_add (struct device *dev, void *res);
void devres_free (void *res);

void pm_runtime_get_noresume (struct device *dev);
int pm_runtime_set_active (struct device *dev);
void pm_runtime_enable (struct device *dev);
int pm_runtime_put_sync (struct device *dev);
int pm_runtime_force_suspend (struct device *dev);
int pm_runtime_force_resume (struct device *dev);

/* ---- regmap ---- */
struct regmap;
struct regmap_config {
  int reg_bits;
  int val_bits;
  int reg_stride;
};
struct regmap *devm_regmap_init_mmio (struct device *dev, void __iomem *regs,
                                      const struct regmap_config *config);
int regmap_read (struct regmap *map, unsigned int reg, unsigned int *val);
int regmap_write (struct regmap *map, unsigned int reg, unsigned int val);

/* ---- reset ---- */
struct reset_control;
struct reset_control *devm_reset_control_get_exclusive (struct device *dev, const char *id);
int reset_control_assert (struct reset_control *rstc);
int reset_control_deassert (struct reset_control *rstc);

/* ---- clk consumer + provider ---- */
struct clk_core {
  const char *name;
  unsigned int num_parents;
  unsigned long flags;
};
struct clk {
  const char *name;
  int prepare_count;
  int enable_count;
  unsigned long rate;
};
struct clk_init_data;
struct clk_hw {
  struct clk_core *core;
  struct clk *clk;
  const struct clk_init_data *init;
};
struct clk_rate_request {
  struct clk_core *core;
  unsigned long rate;
  unsigned long min_rate;
  unsigned long max_rate;
  unsigned long best_parent_rate;
  struct clk_hw *best_parent_hw;
};
struct clk_duty;
struct clk_ops {
  int (*prepare) (struct clk_hw *hw);
  void (*unprepare) (struct clk_hw *hw);
  int (*is_prepared) (struct clk_hw *hw);
  int (*enable) (struct clk_hw *hw);
  void (*disable) (struct clk_hw *hw);
  int (*is_enabled) (struct clk_hw *hw);
  unsigned long (*recalc_rate) (struct clk_hw *hw, unsigned long parent_rate);
  int (*determine_rate) (struct clk_hw *hw, struct clk_rate_request *req);
  int (*set_parent) (struct clk_hw *hw, u8 index);
  u8 (*get_parent) (struct clk_hw *hw);
  int (*set_rate) (struct clk_hw *hw, unsigned long rate, unsigned long parent_rate);
};
struct clk_parent_data {
  const struct clk_hw *hw;
  const char *fw_name;
  const char *name;
  int index;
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
struct clk_mux {
  struct clk_hw hw;
  void __iomem *reg;
  const u32 *table;
  u32 mask;
  u8 shift;
  u8 flags;
  spinlock_t *lock;
};
struct clk_gate {
  struct clk_hw hw;
  void __iomem *reg;
  u8 bit_idx;
  u8 flags;
  spinlock_t *lock;
};
struct clk_hw_onecell_data {
  unsigned int num;
  struct clk_hw *hws[];
};
struct of_phandle_args {
  struct device_node *np;
  int args_count;
  uint32_t args[16];
};

#define CLK_SET_RATE_PARENT       BIT(2)
#define CLK_GATE_SET_TO_DISABLE   BIT(0)
#define CLK_GATE_HIWORD_MASK      BIT(1)
#define CLK_GATE_BIG_ENDIAN       BIT(2)
#define CLK_DIVIDER_ONE_BASED     BIT(0)
#define CLK_DIVIDER_POWER_OF_TWO  BIT(1)
#define CLK_DIVIDER_ALLOW_ZERO    BIT(2)
#define CLK_DIVIDER_HIWORD_MASK   BIT(3)
#define CLK_DIVIDER_ROUND_CLOSEST BIT(4)
#define CLK_DIVIDER_READ_ONLY     BIT(5)
#define CLK_DIVIDER_MAX_AT_ZERO   BIT(6)
#define CLK_DIVIDER_BIG_ENDIAN    BIT(7)
#define CLK_DIVIDER_EVEN_INTEGERS BIT(8)
#define CLK_MUX_INDEX_ONE         BIT(0)
#define CLK_MUX_INDEX_BIT         BIT(1)
#define CLK_MUX_HIWORD_MASK       BIT(2)
#define CLK_MUX_READ_ONLY         BIT(3)
#define CLK_MUX_ROUND_CLOSEST     BIT(4)
#define CLK_MUX_BIG_ENDIAN        BIT(5)

#define clk_div_mask(width) ((1UL << (width)) - 1)
#define to_clk_divider(_hw) container_of (_hw, struct clk_divider, hw)
#define to_clk_mux(_hw)     container_of (_hw, struct clk_mux, hw)
#define to_clk_gate(_hw)    container_of (_hw, struct clk_gate, hw)

unsigned int clk_hw_get_num_parents (const struct clk_hw *hw);
unsigned long clk_hw_get_flags (const struct clk_hw *hw);
const char *clk_hw_get_name (const struct clk_hw *hw);
unsigned long clk_hw_round_rate (struct clk_hw *hw, unsigned long rate);
int clk_mux_determine_rate_flags (struct clk_hw *hw, struct clk_rate_request *req,
                                  unsigned long flags);
int clk_hw_register (struct device *dev, struct clk_hw *hw);
int of_clk_hw_register (struct device_node *node, struct clk_hw *hw);
void clk_hw_unregister (struct clk_hw *hw);
void clk_unregister (struct clk *clk);
struct clk_hw *__clk_get_hw (struct clk *clk);

/* clk-mux.c uses this before defining it (the kernel declares it in
** clk-provider.h). */
void clk_hw_unregister_mux (struct clk_hw *hw);
struct clk_hw *__clk_hw_register_mux (struct device *dev, struct device_node *np,
    const char *name, u8 num_parents, const char * const *parent_names,
    const struct clk_hw **parent_hws, const struct clk_parent_data *parent_data,
    unsigned long flags, void __iomem *reg, u8 shift, u32 mask,
    u8 clk_mux_flags, const u32 *table, spinlock_t *lock);
#define clk_hw_register_mux_table(dev, name, parent_names, num_parents, flags, reg, shift, \
                                  mask, clk_mux_flags, table, lock) \
  __clk_hw_register_mux ((dev), NULL, (name), (num_parents), (parent_names), NULL, NULL, \
                         (flags), (reg), (shift), (mask), (clk_mux_flags), (table), (lock))

struct clk *devm_clk_get (struct device *dev, const char *id);
int clk_prepare_enable (struct clk *clk);
void clk_disable_unprepare (struct clk *clk);
int clk_set_rate (struct clk *clk, unsigned long rate);

struct clk_hw *hshim_register_fixed_factor (struct device *dev, const char *name,
                                            const char *parent_name, unsigned long flags,
                                            unsigned int mult, unsigned int div);
#define devm_clk_hw_register_fixed_factor(dev, name, parent_name, flags, mult, div) \
  hshim_register_fixed_factor ((dev), (name), (parent_name), (flags), (mult), (div))
struct clk_hw *devm_clk_hw_register_composite_pdata (struct device *dev,
    const char *name, const struct clk_parent_data *parent_data, int num_parents,
    struct clk_hw *mux_hw, const struct clk_ops *mux_ops,
    struct clk_hw *rate_hw, const struct clk_ops *rate_ops,
    struct clk_hw *gate_hw, const struct clk_ops *gate_ops,
    unsigned long flags);
struct clk_hw *of_clk_hw_onecell_get (struct of_phandle_args *clkspec, void *data);
int devm_of_clk_add_hw_provider (struct device *dev,
    struct clk_hw *(*get) (struct of_phandle_args *clkspec, void *data), void *data);

/* only reached under CONFIG_RESET_SKY1_AUDSS, which IS_ENABLED says is off */
static inline bool of_property_present (const struct device_node *np, const char *name)
{
  (void) np; (void) name; return false;
}

#endif
