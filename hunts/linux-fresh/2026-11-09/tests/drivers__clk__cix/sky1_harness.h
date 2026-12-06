/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* One translation unit per test: this header pulls in the kernel's generic
** mux and divider helpers and the Sky1 audio-subsystem clock driver
** straight from the checkout (-I$(KERNEL)), then defines the fake
** framework they run on:
**
**   - a 0x100-byte register file behind a fake regmap (out-of-range or
**     misaligned register access fails the test),
**   - devres (LIFO release of allocations and actions),
**   - runtime PM (usage count, disable depth, active/suspended, the
**     force_suspend rules of drivers/base/power/runtime.c),
**   - consumer clocks with prepare/enable counts (an unbalanced disable
**     fails the test, as the clk core WARNs),
**   - composite / fixed-factor registration that records the component
**     clk_hw pointers and ops, so tests can drive the driver's own ops.
**
** Fault injection: when g_fault_armed, the g_fault_at-th fallible call
** (0-based, counted across every fallible shim) fails. */
#ifndef SKY1_HARNESS_H
#define SKY1_HARNESS_H

#include "hegel_c.h"
#include "shim/kshim.h"

#include "drivers/clk/clk-mux.c"
#include "drivers/clk/clk-divider.c"
#include "drivers/clk/cix/clk-sky1-audss.c"

/* ------------------------------------------------------------------ */
/* fault injection                                                     */

static bool g_fault_armed;
static int  g_fault_at = -1;
static int  g_fault_count;
static const char *g_fault_hit;

static bool hshim_fault (const char *what)
{
  if (!g_fault_armed)
    return false;
  if (g_fault_count++ == g_fault_at) {
    g_fault_hit = what;
    return true;
  }
  return false;
}

void hshim_warn (const char *cond, const char *file, int line)
{
  static char msg[256];
  snprintf (msg, sizeof msg, "kernel WARN(%s) at %s:%d", cond, file, line);
  hegel_fail_with_origin ("kernel WARN", msg);
}

/* ------------------------------------------------------------------ */
/* register file + regmap                                              */

#define HSHIM_MMIO_BYTES 0x100u
static u32 g_mmio[HSHIM_MMIO_BYTES / 4];
struct regmap { u32 *base; const struct regmap_config *cfg; };
static struct regmap g_regmap;
static int g_regmap_reads, g_regmap_writes;

static u32 *hshim_reg (unsigned int reg)
{
  if (reg % 4 != 0 || reg >= HSHIM_MMIO_BYTES) {
    static char msg[128];
    snprintf (msg, sizeof msg, "regmap access to offset 0x%x outside the 0x%x-byte block",
              reg, HSHIM_MMIO_BYTES);
    hegel_fail_with_origin ("regmap out of range", msg);
  }
  return &g_regmap.base[reg / 4];
}

int regmap_read (struct regmap *map, unsigned int reg, unsigned int *val)
{
  if (map != &g_regmap)
    hegel_fail ("regmap_read on an unknown regmap");
  g_regmap_reads++;
  *val = *hshim_reg (reg);
  return 0;
}

int regmap_write (struct regmap *map, unsigned int reg, unsigned int val)
{
  if (map != &g_regmap)
    hegel_fail ("regmap_write on an unknown regmap");
  g_regmap_writes++;
  *hshim_reg (reg) = val;
  return 0;
}

void __iomem *devm_platform_ioremap_resource (struct platform_device *pdev, unsigned int index)
{
  (void) pdev; (void) index;
  if (hshim_fault ("ioremap"))
    return ERR_PTR (-ENOMEM);
  return g_mmio;
}

struct regmap *devm_regmap_init_mmio (struct device *dev, void __iomem *regs,
                                      const struct regmap_config *config)
{
  (void) dev;
  if (hshim_fault ("regmap_init"))
    return ERR_PTR (-ENOMEM);
  g_regmap.base = regs;
  g_regmap.cfg = config;
  return &g_regmap;
}

/* ------------------------------------------------------------------ */
/* devres                                                              */

enum { HSHIM_DR_MEM, HSHIM_DR_ACTION, HSHIM_DR_RES };
struct hshim_dr {
  struct hshim_dr *next;
  int kind;
  void (*action) (void *);
  dr_release_t release;
  void *data;
  unsigned char payload[] __attribute__ ((aligned (16)));
};
static struct hshim_dr *g_devres;
static int g_devres_live;

static struct hshim_dr *hshim_dr_new (int kind, size_t size)
{
  struct hshim_dr *n = calloc (1, sizeof *n + size);
  if (!n)
    abort ();
  n->kind = kind;
  return n;
}

static void hshim_dr_push (struct hshim_dr *n)
{
  n->next = g_devres;
  g_devres = n;
  g_devres_live++;
}

void *hshim_devm_zalloc (struct device *dev, size_t size)
{
  (void) dev;
  if (hshim_fault ("devm_kzalloc"))
    return NULL;
  struct hshim_dr *n = hshim_dr_new (HSHIM_DR_MEM, size);
  hshim_dr_push (n);
  return n->payload;
}

int devm_add_action_or_reset (struct device *dev, void (*action) (void *), void *data)
{
  (void) dev;
  if (hshim_fault ("devm_add_action")) {
    action (data);
    return -ENOMEM;
  }
  struct hshim_dr *n = hshim_dr_new (HSHIM_DR_ACTION, 0);
  n->action = action;
  n->data = data;
  hshim_dr_push (n);
  return 0;
}

void *devres_alloc (dr_release_t release, size_t size, gfp_t gfp)
{
  (void) gfp;
  struct hshim_dr *n = hshim_dr_new (HSHIM_DR_RES, size);
  n->release = release;
  return n->payload;
}

void devres_add (struct device *dev, void *res)
{
  (void) dev;
  hshim_dr_push ((struct hshim_dr *) ((unsigned char *) res - offsetof (struct hshim_dr, payload)));
}

void devres_free (void *res)
{
  if (res)
    free ((unsigned char *) res - offsetof (struct hshim_dr, payload));
}

/* Release everything, last registered first (what the driver core does
** when probe fails or the device is unbound). */
static void hshim_devres_release_all (struct device *dev)
{
  while (g_devres) {
    struct hshim_dr *n = g_devres;
    g_devres = n->next;
    g_devres_live--;
    if (n->kind == HSHIM_DR_ACTION)
      n->action (n->data);
    else if (n->kind == HSHIM_DR_RES)
      n->release (dev, n->payload);
    free (n);
  }
}

/* ------------------------------------------------------------------ */
/* consumer clocks: the four subsystem inputs                          */

#define HSHIM_NPARENTS 4
static struct clk g_parent_clk[HSHIM_NPARENTS];
static const char *const g_parent_ids[HSHIM_NPARENTS] = { "x8k", "x11k", "sys", "48m" };

struct clk *devm_clk_get (struct device *dev, const char *id)
{
  (void) dev;
  if (hshim_fault ("devm_clk_get"))
    return ERR_PTR (-EPROBE_DEFER);
  for (int i = 0; i < HSHIM_NPARENTS; i++)
    if (id && strcmp (id, g_parent_ids[i]) == 0) {
      g_parent_clk[i].name = g_parent_ids[i];
      return &g_parent_clk[i];
    }
  hegel_fail ("devm_clk_get: con_id not among the four the binding names");
  return ERR_PTR (-ENOENT);
}

int clk_prepare_enable (struct clk *clk)
{
  if (hshim_fault ("clk_prepare_enable"))
    return -EIO;
  clk->prepare_count++;
  clk->enable_count++;
  return 0;
}

void clk_disable_unprepare (struct clk *clk)
{
  if (!clk)
    return;
  if (clk->enable_count <= 0 || clk->prepare_count <= 0) {
    static char msg[128];
    snprintf (msg, sizeof msg, "clk_disable_unprepare(%s) with enable_count %d (already disabled)",
              clk->name ? clk->name : "?", clk->enable_count);
    hegel_fail_with_origin ("unbalanced clk disable", msg);
  }
  clk->enable_count--;
  clk->prepare_count--;
}

int clk_set_rate (struct clk *clk, unsigned long rate)
{
  if (hshim_fault ("clk_set_rate"))
    return -EINVAL;
  clk->rate = rate;
  return 0;
}

/* ------------------------------------------------------------------ */
/* reset                                                               */

struct reset_control { bool asserted; int asserts, deasserts; };
static struct reset_control g_rst;

struct reset_control *devm_reset_control_get_exclusive (struct device *dev, const char *id)
{
  (void) dev; (void) id;
  if (hshim_fault ("reset_get"))
    return ERR_PTR (-EPROBE_DEFER);
  return &g_rst;
}

int reset_control_assert (struct reset_control *rstc)
{
  rstc->asserted = true;
  rstc->asserts++;
  return 0;
}

int reset_control_deassert (struct reset_control *rstc)
{
  if (hshim_fault ("reset_deassert"))
    return -EIO;
  rstc->asserted = false;
  rstc->deasserts++;
  return 0;
}

/* ------------------------------------------------------------------ */
/* runtime PM                                                          */

static int hshim_rpm_suspend_cb (struct device *dev)
{
  const struct dev_pm_ops *pm = sky1_audss_clk_driver.driver.pm;
  return pm && pm->runtime_suspend ? pm->runtime_suspend (dev) : 0;
}

static int hshim_rpm_resume_cb (struct device *dev)
{
  const struct dev_pm_ops *pm = sky1_audss_clk_driver.driver.pm;
  return pm && pm->runtime_resume ? pm->runtime_resume (dev) : 0;
}

void pm_runtime_get_noresume (struct device *dev) { dev->rpm_usage++; }

int pm_runtime_set_active (struct device *dev)
{
  if (dev->rpm_disable_depth > 0)
    dev->rpm_active = true;
  return 0;
}

void pm_runtime_enable (struct device *dev)
{
  if (dev->rpm_disable_depth > 0)
    dev->rpm_disable_depth--;
}

static void hshim_pm_runtime_disable (struct device *dev) { dev->rpm_disable_depth++; }

int pm_runtime_put_sync (struct device *dev)
{
  if (dev->rpm_usage <= 0) {
    hegel_fail_with_origin ("rpm usage underflow", "pm_runtime_put_sync with usage count 0");
  }
  if (--dev->rpm_usage > 0)
    return 0;
  if (dev->rpm_disable_depth > 0 || !dev->rpm_active)
    return 0;
  int ret = hshim_rpm_suspend_cb (dev);
  if (ret == 0)
    dev->rpm_active = false;
  return ret;
}

/* consumer side: what the clk core does before touching provider ops */
static int hshim_pm_runtime_get_sync (struct device *dev)
{
  dev->rpm_usage++;
  if (dev->rpm_active || dev->rpm_disable_depth > 0)
    return 0;
  int ret = hshim_rpm_resume_cb (dev);
  if (ret == 0)
    dev->rpm_active = true;
  return ret;
}

int pm_runtime_force_suspend (struct device *dev)
{
  hshim_pm_runtime_disable (dev);
  if (!dev->rpm_active || dev->rpm_needs_force_resume)
    return 0;
  int ret = hshim_rpm_suspend_cb (dev);
  if (ret) {
    pm_runtime_enable (dev);
    return ret;
  }
  if (dev->rpm_usage <= 1)
    dev->rpm_active = false;
  else
    dev->rpm_needs_force_resume = true;
  return 0;
}

int pm_runtime_force_resume (struct device *dev)
{
  int ret = 0;
  if (dev->rpm_needs_force_resume || !dev->rpm_active) {
    ret = hshim_rpm_resume_cb (dev);
    if (ret == 0)
      dev->rpm_active = true;
    dev->rpm_needs_force_resume = false;
  }
  pm_runtime_enable (dev);
  return ret;
}

/* ------------------------------------------------------------------ */
/* clk provider side                                                   */

struct hshim_composite {
  struct clk_hw hw;
  struct clk_core core;
  struct clk clk;
  struct clk_hw *mux_hw, *rate_hw, *gate_hw;
  const struct clk_ops *mux_ops, *rate_ops, *gate_ops;
  const struct clk_parent_data *parent_data;
  bool fixed;
  const char *fixed_parent;
  unsigned int mult, div;
};

#define HSHIM_MAX_REGISTERED 64
static struct hshim_composite *g_registered[HSHIM_MAX_REGISTERED];
static int g_n_registered;

static struct hshim_composite *hshim_new_clk (struct device *dev, const char *name,
                                              unsigned int num_parents, unsigned long flags)
{
  struct hshim_composite *c = hshim_devm_zalloc (dev, sizeof *c);
  if (!c)
    return NULL;
  c->core.name = name;
  c->core.num_parents = num_parents;
  c->core.flags = flags;
  c->clk.name = name;
  c->hw.core = &c->core;
  c->hw.clk = &c->clk;
  if (g_n_registered < HSHIM_MAX_REGISTERED)
    g_registered[g_n_registered++] = c;
  return c;
}

struct clk_hw *hshim_register_fixed_factor (struct device *dev, const char *name,
                                            const char *parent_name, unsigned long flags,
                                            unsigned int mult, unsigned int div)
{
  if (hshim_fault ("fixed_factor"))
    return ERR_PTR (-ENOMEM);
  struct hshim_composite *c = hshim_new_clk (dev, name, 1, flags);
  if (!c)
    return ERR_PTR (-ENOMEM);
  c->fixed = true;
  c->fixed_parent = parent_name;
  c->mult = mult;
  c->div = div;
  return &c->hw;
}

/* As __clk_hw_register_composite: each component's hw shares the
** composite's core, and the ops it needs must be present. */
struct clk_hw *devm_clk_hw_register_composite_pdata (struct device *dev,
    const char *name, const struct clk_parent_data *parent_data, int num_parents,
    struct clk_hw *mux_hw, const struct clk_ops *mux_ops,
    struct clk_hw *rate_hw, const struct clk_ops *rate_ops,
    struct clk_hw *gate_hw, const struct clk_ops *gate_ops,
    unsigned long flags)
{
  if (hshim_fault ("composite_register"))
    return ERR_PTR (-ENOMEM);
  if (mux_hw && mux_ops && !mux_ops->get_parent)
    return ERR_PTR (-EINVAL);
  if (rate_hw && rate_ops && !rate_ops->recalc_rate)
    return ERR_PTR (-EINVAL);
  if (gate_hw && gate_ops && (!gate_ops->is_enabled || !gate_ops->enable || !gate_ops->disable))
    return ERR_PTR (-EINVAL);
  if (num_parents > 1 && !(mux_hw && mux_ops))
    return ERR_PTR (-EINVAL);  /* the core would need get_parent */
  struct hshim_composite *c = hshim_new_clk (dev, name, (unsigned int) num_parents, flags);
  if (!c)
    return ERR_PTR (-ENOMEM);
  c->parent_data = parent_data;
  if (mux_hw && mux_ops) { c->mux_hw = mux_hw; c->mux_ops = mux_ops; mux_hw->core = &c->core; }
  if (rate_hw && rate_ops) { c->rate_hw = rate_hw; c->rate_ops = rate_ops; rate_hw->core = &c->core; }
  if (gate_hw && gate_ops) { c->gate_hw = gate_hw; c->gate_ops = gate_ops; gate_hw->core = &c->core; }
  if (mux_hw) mux_hw->clk = &c->clk;
  if (rate_hw) rate_hw->clk = &c->clk;
  if (gate_hw) gate_hw->clk = &c->clk;
  return &c->hw;
}

static struct clk_hw_onecell_data *g_provider_data;
static struct clk_hw *(*g_provider_get) (struct of_phandle_args *, void *);

struct clk_hw *of_clk_hw_onecell_get (struct of_phandle_args *clkspec, void *data)
{
  struct clk_hw_onecell_data *hw_data = data;
  unsigned int idx = clkspec->args[0];
  if (idx >= hw_data->num)
    return ERR_PTR (-EINVAL);
  return hw_data->hws[idx];
}

int devm_of_clk_add_hw_provider (struct device *dev,
    struct clk_hw *(*get) (struct of_phandle_args *clkspec, void *data), void *data)
{
  (void) dev;
  if (hshim_fault ("add_hw_provider"))
    return -ENOMEM;
  g_provider_get = get;
  g_provider_data = data;
  return 0;
}

unsigned int clk_hw_get_num_parents (const struct clk_hw *hw)
{
  if (!hw->core)
    hegel_fail ("clk_hw_get_num_parents on a hw with no core (not registered)");
  return hw->core->num_parents;
}

unsigned long clk_hw_get_flags (const struct clk_hw *hw)
{
  if (!hw->core)
    hegel_fail ("clk_hw_get_flags on a hw with no core (not registered)");
  return hw->core->flags;
}

const char *clk_hw_get_name (const struct clk_hw *hw)
{
  return hw->core ? hw->core->name : "?";
}

unsigned long clk_hw_round_rate (struct clk_hw *hw, unsigned long rate)
{
  (void) hw;
  return rate;
}

int clk_mux_determine_rate_flags (struct clk_hw *hw, struct clk_rate_request *req,
                                  unsigned long flags)
{
  (void) hw; (void) req; (void) flags;
  return 0;
}

int clk_hw_register (struct device *dev, struct clk_hw *hw) { (void) dev; (void) hw; return 0; }
int of_clk_hw_register (struct device_node *node, struct clk_hw *hw) { (void) node; (void) hw; return 0; }
void clk_hw_unregister (struct clk_hw *hw) { (void) hw; }
void clk_unregister (struct clk *clk) { (void) clk; }
struct clk_hw *__clk_get_hw (struct clk *clk) { (void) clk; return NULL; }

const void *device_get_match_data (const struct device *dev)
{
  (void) dev;
  return sky1_audss_clk_of_match[0].data;
}

/* ------------------------------------------------------------------ */
/* test-facing helpers                                                 */

static struct platform_device g_pdev;

#define SKY1_NCFG ((int) ARRAY_SIZE (sky1_audss_clks))

/* Fresh world: zeroed registers, no devres, PM disabled (depth 1) and
** suspended, as a device before probe. */
static void sky1_world_reset (void)
{
  memset (g_mmio, 0, sizeof g_mmio);
  memset (&g_regmap, 0, sizeof g_regmap);
  memset (g_parent_clk, 0, sizeof g_parent_clk);
  memset (&g_rst, 0, sizeof g_rst);
  memset (&g_pdev, 0, sizeof g_pdev);
  g_pdev.dev.rpm_disable_depth = 1;
  g_devres = NULL;
  g_devres_live = 0;
  g_n_registered = 0;
  g_provider_data = NULL;
  g_provider_get = NULL;
  g_fault_armed = false;
  g_fault_at = -1;
  g_fault_count = 0;
  g_fault_hit = NULL;
  for (size_t i = 0; i < ARRAY_SIZE (sky1_reg_save); i++)
    sky1_reg_save[i][1] = 0;
}

static int sky1_probe (void)
{
  return sky1_audss_clk_probe (&g_pdev);
}

/* Probe with no faults; a failure here is a harness problem. */
static void sky1_probe_ok (void)
{
  int ret = sky1_probe ();
  if (ret != 0) {
    char msg[96];
    snprintf (msg, sizeof msg, "fault-free probe returned %d", ret);
    hegel_health_fail (msg);
  }
  if (!g_provider_data)
    hegel_health_fail ("probe succeeded without registering a clock provider");
}

static struct hshim_composite *sky1_clk (unsigned int id)
{
  if (!g_provider_data || id >= g_provider_data->num || !g_provider_data->hws[id])
    return NULL;
  if (IS_ERR (g_provider_data->hws[id]))
    return NULL;
  return container_of (g_provider_data->hws[id], struct hshim_composite, hw);
}

/* Fill the five documented registers (and the rest of the block) with
** drawn values: hardware state after boot is not under the driver's
** control. */
static void sky1_draw_regs (hegel_testcase *tc)
{
  for (size_t i = 0; i < ARRAY_SIZE (g_mmio); i++)
    g_mmio[i] = 0;
  g_mmio[INFO_HIFI0 / 4]    = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  g_mmio[INFO_CLK_GATE / 4] = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  g_mmio[INFO_CLK_DIV / 4]  = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  g_mmio[INFO_CLK_MUX / 4]  = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  g_mmio[INFO_MCLK / 4]     = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
}

/* Indices into sky1_audss_clks[] of the entries that have a mux (kind 0),
** a divider (kind 1) or a gate (kind 2).  Returns the count. */
enum { SKY1_MUX = 0, SKY1_DIV = 1, SKY1_GATE = 2 };
static int sky1_cfgs_with (int kind, int *out)
{
  int n = 0;
  for (int i = 0; i < SKY1_NCFG; i++) {
    const struct composite_clk_cfg *c = &sky1_audss_clks[i];
    int off = kind == SKY1_MUX ? c->mux_cfg->offset
            : kind == SKY1_DIV ? c->div_cfg->offset : c->gate_cfg->offset;
    if (off >= 0)
      out[n++] = i;
  }
  return n;
}

/* Observable state of one clock, through the driver's own ops. */
struct sky1_obs {
  int parent;            /* get_parent, or -1 without a mux */
  unsigned long rate;    /* recalc_rate(1e9), or 0 without a divider */
  int enabled;           /* is_enabled, or -1 without a gate */
};

#define SKY1_OBS_PARENT_RATE 1000000000UL

static struct sky1_obs sky1_observe (struct hshim_composite *c)
{
  struct sky1_obs o = { -1, 0, -1 };
  if (c->mux_hw)
    o.parent = c->mux_ops->get_parent (c->mux_hw);
  if (c->rate_hw)
    o.rate = c->rate_ops->recalc_rate (c->rate_hw, SKY1_OBS_PARENT_RATE);
  if (c->gate_hw)
    o.enabled = c->gate_ops->is_enabled (c->gate_hw);
  return o;
}

/* Isolation: one operation of the given kind on one drawn clock (enable or
** disable a gate, set_parent on a mux, set_rate of a determined rate on a
** divider) must leave the observable state of every OTHER registered
** clock unchanged.  The clk framework keeps per-clock enable counts, parent
** and rate caches; a register field two clk_hws share is changed behind
** its back. */
static void sky1_check_isolation (hegel_testcase *tc, int kind)
{
  static int idx[64];
  static struct sky1_obs before[SKY1_AUDSS_NUM_CLKS];
  sky1_world_reset ();
  sky1_probe_ok ();
  int n = sky1_cfgs_with (kind, idx);
  if (n == 0)
    hegel_health_fail ("no clock of that kind in the table");
  const struct composite_clk_cfg *cfg = &sky1_audss_clks[idx[hegel_draw_int (tc, 0, n - 1)]];
  struct hshim_composite *a = sky1_clk (cfg->id);
  if (!a)
    hegel_health_fail ("drawn clock not registered");
  sky1_draw_regs (tc);

  for (unsigned int id = 0; id < SKY1_AUDSS_NUM_CLKS; id++) {
    struct hshim_composite *o = sky1_clk (id);
    if (o)
      before[id] = sky1_observe (o);
  }

  char note[192];
  if (kind == SKY1_GATE) {
    bool en = hegel_draw_bool (tc);
    snprintf (note, sizeof note, "%s %s", en ? "enable" : "disable", cfg->name);
    hegel_note (tc, note);
    if (en)
      a->gate_ops->enable (a->gate_hw);
    else
      a->gate_ops->disable (a->gate_hw);
  } else if (kind == SKY1_MUX) {
    int p = hegel_draw_int (tc, 0, cfg->num_parents - 1);
    snprintf (note, sizeof note, "set_parent(%s, %d)", cfg->name, p);
    hegel_note (tc, note);
    a->mux_ops->set_parent (a->mux_hw, (u8) p);
  } else {
    unsigned long target = (unsigned long) hegel_draw_u64 (tc, 1000, SKY1_OBS_PARENT_RATE);
    struct clk_rate_request req = {
      .rate = target, .max_rate = ULONG_MAX,
      .best_parent_rate = SKY1_OBS_PARENT_RATE,
    };
    a->rate_ops->determine_rate (a->rate_hw, &req);
    snprintf (note, sizeof note, "set_rate(%s, %lu) [asked %lu]", cfg->name, req.rate, target);
    hegel_note (tc, note);
    a->rate_ops->set_rate (a->rate_hw, req.rate, SKY1_OBS_PARENT_RATE);
  }

  for (unsigned int id = 0; id < SKY1_AUDSS_NUM_CLKS; id++) {
    struct hshim_composite *o = sky1_clk (id);
    if (!o || o == a)
      continue;
    struct sky1_obs now = sky1_observe (o);
    HEGEL_ASSERT (now.enabled == before[id].enabled,
                  "%s on %s changed is_enabled of %s: %d -> %d",
                  note, cfg->name, o->core.name, before[id].enabled, now.enabled);
    HEGEL_ASSERT (now.parent == before[id].parent,
                  "%s on %s changed the parent of %s: %d -> %d",
                  note, cfg->name, o->core.name, before[id].parent, now.parent);
    HEGEL_ASSERT (now.rate == before[id].rate,
                  "%s on %s changed the rate of %s: %lu -> %lu",
                  note, cfg->name, o->core.name, before[id].rate, now.rate);
  }
}

#endif
