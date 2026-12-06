/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for drivers/pinctrl/ultrarisc (H30, fresh hunt 2026-11-09).
**
** Compiles the kernel's pinctrl-ultrarisc.c and pinctrl-dp1000.c straight
** from the checkout (#include of the .c, so the static ops are reachable),
** over shims in shim/linux/ and the kernel's own <linux/pinctrl/*.h>
** (found through -idirafter $(KERNEL)/include).  What the pinctrl core
** would provide (pin descriptors, generic groups and functions,
** registration) is a small userspace model defined here; MMIO is a fake
** register file that fails the case on any access outside the DP1000
** mux/conf windows or misaligned.
**
** Everything is a fresh process per test case (fork mode), so the
** harness never frees. */
#ifndef UR_HARNESS_H
#define UR_HARNESS_H

#include "hegel_c.h"

#include <drivers/pinctrl/ultrarisc/pinctrl-ultrarisc.c>
#include <drivers/pinctrl/ultrarisc/pinctrl-dp1000.c>

/* ---- fake MMIO ---------------------------------------------------------- */

#define UR_MMIO_BYTES 0x400u
#define UR_FUNC_LO    0x2c0u   /* PORTA_FUNC .. PORTLPC_FUNC (5 regs) */
#define UR_FUNC_HI    0x2d4u
#define UR_CONF_LO    0x310u   /* PORTA_CONF .. PORTLPC_CONF + 1 (7 regs) */
#define UR_CONF_HI    0x32cu

int ur_lock_depth;
static u32 ur_mmio[UR_MMIO_BYTES / 4];
static unsigned long ur_mmio_writes;

static size_t ur_mmio_off (const volatile void *addr)
{
  uintptr_t a = (uintptr_t) addr, b = (uintptr_t) ur_mmio;
  char msg[160];
  if (a < b || a - b >= UR_MMIO_BYTES || ((a - b) & 3u)) {
    snprintf (msg, sizeof msg, "MMIO access outside the register file or misaligned: %#lx",
              (unsigned long) (a - b));
    hegel_fail (msg);
  }
  size_t off = a - b;
  if (!((off >= UR_FUNC_LO && off < UR_FUNC_HI) || (off >= UR_CONF_LO && off < UR_CONF_HI))) {
    snprintf (msg, sizeof msg, "MMIO access at %#zx, outside the DP1000 mux/conf windows", off);
    hegel_fail (msg);
  }
  return off;
}

u32 readl_relaxed (const volatile void __iomem *addr)
{
  return ur_mmio[ur_mmio_off (addr) / 4];
}

void writel_relaxed (u32 val, volatile void __iomem *addr)
{
  size_t off = ur_mmio_off (addr);
  if (ur_lock_depth <= 0)
    hegel_fail ("MMIO write outside the controller lock");
  ur_mmio[off / 4] = val;
  ur_mmio_writes++;
}

void __iomem *devm_platform_ioremap_resource (struct platform_device *pdev, unsigned int idx)
{
  (void) pdev; (void) idx;
  return (void __iomem *) ur_mmio;
}

/* ---- the pinctrl core, as far as the driver sees it --------------------- */

void *pinctrl_dev_get_drvdata (struct pinctrl_dev *pctldev)
{
  return pctldev->driver_data;
}

int pinctrl_enable (struct pinctrl_dev *pctldev)
{
  (void) pctldev;
  return 0;
}

int devm_pinctrl_register_and_init (struct device *dev, const struct pinctrl_desc *pctldesc,
                                    void *driver_data, struct pinctrl_dev **out)
{
  struct pinctrl_dev *p = calloc (1, sizeof *p);
  if (!p)
    return -ENOMEM;
  p->desc = pctldesc;
  p->dev = dev;
  p->driver_data = driver_data;
  for (unsigned int i = 0; i < pctldesc->npins; i++) {
    const struct pinctrl_pin_desc *pin = &pctldesc->pins[i];
    struct pin_desc *d = calloc (1, sizeof *d);
    if (!d)
      return -ENOMEM;
    d->pctldev = p;
    d->name = pin->name;
    d->drv_data = pin->drv_data;
    if (radix_tree_insert (&p->pin_desc_tree, pin->number, d))
      return -EINVAL;
  }
  *out = p;
  return 0;
}

void pinconf_generic_dt_free_map (struct pinctrl_dev *pctldev, struct pinctrl_map *map,
                                  unsigned int num_maps)
{
  (void) pctldev; (void) map; (void) num_maps;
}

int pinctrl_generic_get_group_count (struct pinctrl_dev *pctldev)
{
  return (int) pctldev->num_groups;
}

struct group_desc *pinctrl_generic_get_group (struct pinctrl_dev *pctldev,
                                              unsigned int group_selector)
{
  return radix_tree_lookup (&pctldev->pin_group_tree, group_selector);
}

const char *pinctrl_generic_get_group_name (struct pinctrl_dev *pctldev,
                                            unsigned int group_selector)
{
  struct group_desc *g = pinctrl_generic_get_group (pctldev, group_selector);
  return g ? g->grp.name : NULL;
}

int pinctrl_generic_get_group_pins (struct pinctrl_dev *pctldev, unsigned int group_selector,
                                    const unsigned int **pins, unsigned int *npins)
{
  struct group_desc *g = pinctrl_generic_get_group (pctldev, group_selector);
  if (!g)
    return -EINVAL;
  *pins = g->grp.pins;
  *npins = g->grp.npins;
  return 0;
}

int pinctrl_get_group_selector (struct pinctrl_dev *pctldev, const char *pin_group)
{
  for (unsigned int i = 0; i < pctldev->num_groups; i++) {
    struct group_desc *g = pinctrl_generic_get_group (pctldev, i);
    if (g && !strcmp (g->grp.name, pin_group))
      return (int) i;
  }
  return -EINVAL;
}

int pinmux_generic_get_function_count (struct pinctrl_dev *pctldev)
{
  return (int) pctldev->num_functions;
}

const struct function_desc *pinmux_generic_get_function (struct pinctrl_dev *pctldev,
                                                         unsigned int selector)
{
  return radix_tree_lookup (&pctldev->pin_function_tree, selector);
}

const char *pinmux_generic_get_function_name (struct pinctrl_dev *pctldev, unsigned int selector)
{
  const struct function_desc *f = pinmux_generic_get_function (pctldev, selector);
  return f ? f->func->name : NULL;
}

int pinmux_generic_get_function_groups (struct pinctrl_dev *pctldev, unsigned int selector,
                                        const char * const **groups,
                                        unsigned int * const ngroups)
{
  const struct function_desc *f = pinmux_generic_get_function (pctldev, selector);
  if (!f)
    return -EINVAL;
  *groups = f->func->groups;
  *ngroups = (unsigned int) f->func->ngroups;
  return 0;
}

/* ---- harness state ------------------------------------------------------ */

static struct platform_device ur_pdev;
static struct ur_pinctrl *ur_pctrl;
static struct pinctrl_dev *ur_pctldev;

#define UR_NPINS   53u     /* DP1000: PA0..PD7 (0..39), LPC0..LPC12 (40..52) */
#define UR_NPORTS  5u

static const char *const ur_func_names[] = {
  "gpio", "i2c", "pwm", "spi", "uart", "lpc", "espi", "nand", "",
};
#define UR_NFUNC_NAMES ((int) (sizeof ur_func_names / sizeof ur_func_names[0]))

/* Probe the DP1000 controller over a register file filled from draws
** (random_regs) or zeroed. */
static void ur_setup (hegel_testcase *tc, bool random_regs)
{
  memset (ur_mmio, 0, sizeof ur_mmio);
  if (random_regs) {
    for (u32 off = UR_FUNC_LO; off < UR_FUNC_HI; off += 4)
      ur_mmio[off / 4] = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
    for (u32 off = UR_CONF_LO; off < UR_CONF_HI; off += 4)
      ur_mmio[off / 4] = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  }
  ur_mmio_writes = 0;
  ur_lock_depth = 0;
  memset (&ur_pdev, 0, sizeof ur_pdev);
  ur_pdev.dev.init_name = "dp1000-pinctrl";
  int ret = ur_dp1000_pinctrl_probe (&ur_pdev);
  if (ret) {
    char msg[64];
    snprintf (msg, sizeof msg, "probe failed: %d", ret);
    hegel_fail (msg);
  }
  ur_pctrl = ur_pdev.dev.driver_data;
  ur_pctldev = ur_pctrl->pctl_dev;
}

/* Register a generic group (as pinctrl_generic_pins_function_dt_subnode_to_map
** builds it: every pin carries the node's "function" string) plus a
** one-group function of the same name.  Returns the group selector. */
static unsigned int ur_add_group (const unsigned int *pins, unsigned int npins,
                                  const char *function)
{
  struct pinctrl_dev *p = ur_pctldev;
  unsigned int sel = p->num_groups;
  char *name = calloc (1, 24);
  const char **funcs = calloc (npins ? npins : 1, sizeof *funcs);
  unsigned int *pcopy = calloc (npins ? npins : 1, sizeof *pcopy);
  struct group_desc *g = calloc (1, sizeof *g);
  const char **gnames = calloc (1, sizeof *gnames);
  struct pinfunction *pf = calloc (1, sizeof *pf);
  struct function_desc *fd = calloc (1, sizeof *fd);

  snprintf (name, 24, "grp%u", sel);
  for (unsigned int i = 0; i < npins; i++) {
    funcs[i] = function;
    pcopy[i] = pins[i];
  }
  g->grp.name = name;
  g->grp.pins = pcopy;
  g->grp.npins = npins;
  g->data = funcs;
  radix_tree_insert (&p->pin_group_tree, sel, g);
  p->num_groups++;

  gnames[0] = name;
  pf->name = function;
  pf->groups = gnames;
  pf->ngroups = 1;
  fd->func = pf;
  radix_tree_insert (&p->pin_function_tree, p->num_functions, fd);
  p->num_functions++;
  return sel;
}

/* ---- the DP1000 layout as documented by the driver's tables ------------- */

static unsigned int ur_port_of (unsigned int pin)
{
  return pin < 16 ? 0 : pin < 24 ? 1 : pin < 32 ? 2 : pin < 40 ? 3 : 4;
}

static const u32 ur_port_base[UR_NPORTS] = { 0, 16, 24, 32, 40 };
static const u32 ur_port_func[UR_NPORTS] = { 0x2c0, 0x2c4, 0x2c8, 0x2cc, 0x2d0 };
static const u32 ur_port_conf[UR_NPORTS] = { 0x310, 0x318, 0x31c, 0x320, 0x324 };

/* conf nibble of pin: register offset and bit shift */
static void ur_conf_slot (unsigned int pin, u32 *off, u32 *shift)
{
  unsigned int port = ur_port_of (pin);
  u32 o = pin - ur_port_base[port];
  *off = ur_port_conf[port] + (o / 8) * 4;
  *shift = (o % 8) * 4;
}

static u32 ur_conf_nibble (const u32 *regs, unsigned int pin)
{
  u32 off, shift;
  ur_conf_slot (pin, &off, &shift);
  return (regs[off / 4] >> shift) & 0xfu;
}

static void ur_set_conf_nibble (u32 *regs, unsigned int pin, u32 v)
{
  u32 off, shift;
  ur_conf_slot (pin, &off, &shift);
  regs[off / 4] = (regs[off / 4] & ~(0xfu << shift)) | ((v & 0xfu) << shift);
}

/* mux mode of pin (UR_FUNC_DEFAULT, UR_FUNC_0, UR_FUNC_1 or both bits) */
static void ur_set_mux_bits (u32 *regs, unsigned int pin, u32 mode)
{
  unsigned int port = ur_port_of (pin);
  u32 o = pin - ur_port_base[port];
  u32 *r = &regs[ur_port_func[port] / 4];
  *r &= ~((UR_FUNC_0 | UR_FUNC_1) << o);
  *r |= mode << o;
}

static void ur_dump_diff (hegel_testcase *tc, const u32 *model)
{
  char msg[96];
  for (u32 i = 0; i < UR_MMIO_BYTES / 4; i++)
    if (ur_mmio[i] != model[i]) {
      snprintf (msg, sizeof msg, "reg %#x: hw %#010x model %#010x", i * 4, ur_mmio[i], model[i]);
      hegel_note (tc, msg);
    }
}

/* ---- config generation -------------------------------------------------- */

static const u32 ur_strengths[4] = { 20, 27, 33, 40 };

/* Draw one packed generic config: mostly the ones the driver handles,
** sometimes an unsupported strength or an arbitrary parameter. */
static unsigned long ur_draw_config (hegel_testcase *tc)
{
  int kind = hegel_draw_int (tc, 0, 8);
  switch (kind) {
  case 0: return pinconf_to_config_packed (PIN_CONFIG_BIAS_DISABLE, hegel_draw_int (tc, 0, 1));
  case 1: return pinconf_to_config_packed (PIN_CONFIG_BIAS_HIGH_IMPEDANCE, 1);
  case 2: return pinconf_to_config_packed (PIN_CONFIG_BIAS_PULL_UP, hegel_draw_int (tc, 0, 100000));
  case 3: return pinconf_to_config_packed (PIN_CONFIG_BIAS_PULL_DOWN, hegel_draw_int (tc, 0, 100000));
  case 4: return pinconf_to_config_packed (PIN_CONFIG_BIAS_PULL_PIN_DEFAULT, 1);
  case 5: return pinconf_to_config_packed (PIN_CONFIG_DRIVE_STRENGTH,
                                           ur_strengths[hegel_draw_int (tc, 0, 3)]);
  case 6: return pinconf_to_config_packed (PIN_CONFIG_DRIVE_STRENGTH, hegel_draw_int (tc, 0, 64));
  case 7: return pinconf_to_config_packed (PIN_CONFIG_PERSIST_STATE, hegel_draw_int (tc, 0, 1));
  default:
    return pinconf_to_config_packed ((enum pin_config_param) hegel_draw_int (tc, 0, 0xff),
                                     (u32) hegel_draw_int (tc, 0, 0xffffff));
  }
}

/* Reference for ur_config_to_hw on a 4-bit conf nibble, written from the
** register description in pinctrl-ultrarisc.h (pull in bits 3:2: 0 off,
** 1 up, 2 down; drive index in bits 1:0 into 20/27/33/40 mA). */
static int ur_model_apply (unsigned long config, u32 *nib)
{
  enum pin_config_param p = pinconf_to_config_param (config);
  u32 arg = pinconf_to_config_argument (config);
  switch (p) {
  case PIN_CONFIG_BIAS_DISABLE:
  case PIN_CONFIG_BIAS_HIGH_IMPEDANCE:
    *nib = (*nib & ~0xcu) | (0u << 2); return 0;
  case PIN_CONFIG_BIAS_PULL_UP:
    *nib = (*nib & ~0xcu) | (1u << 2); return 0;
  case PIN_CONFIG_BIAS_PULL_DOWN:
  case PIN_CONFIG_BIAS_PULL_PIN_DEFAULT:
    *nib = (*nib & ~0xcu) | (2u << 2); return 0;
  case PIN_CONFIG_DRIVE_STRENGTH:
    for (u32 i = 0; i < 4; i++)
      if (ur_strengths[i] == arg) { *nib = (*nib & ~0x3u) | i; return 0; }
    return -EINVAL;
  case PIN_CONFIG_PERSIST_STATE:
    return -ENOTSUPP;
  default:
    return -EOPNOTSUPP;
  }
}

#endif
