/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for the pinctrl subsystem core: core.c + pinmux.c + pinconf.c in
** one translation unit (CONFIG_PINMUX, CONFIG_PINCONF, CONFIG_GENERIC_PINCONF,
** generic groups and functions, GPIOLIB, PM; no OF, no debugfs), and "fk",
** a fake pin controller driver drawn per case: sparse pins (some
** anonymous), groups (pins may overlap between groups), functions over the
** groups, pinmux ops (strict or not, with or without function_is_gpio) and
** pinconf ops, either as the driver's own tables or through the generic
** group / function helpers.  The fake driver records what the core asks of
** it (request / free per pin, gpio enable / disable, set_mux, configs) and
** can fail set_mux / config_set / request on a drawn call. */
#ifndef PC_CORE_HARNESS_H
#define PC_CORE_HARNESS_H

#define CONFIG_PINCTRL 1
#define CONFIG_PINMUX 1
#define CONFIG_PINCONF 1
#define CONFIG_GENERIC_PINCONF 1
#define CONFIG_GENERIC_PINCTRL_GROUPS 1
#define CONFIG_GENERIC_PINMUX_FUNCTIONS 1
#define CONFIG_GPIOLIB 1
#define CONFIG_PM 1

#include "hegel_c.h"
#include "pc_world.h"
#include PC_CORE_C
#include PC_PINMUX_C
#include PC_PINCONF_C

#define FK_MAXPINS   16
#define FK_PINSPACE  64
#define FK_MAXGROUPS 8
#define FK_MAXFUNCS  5
#define FK_GPINS     5

struct fk_group {
  char name[16];
  unsigned int pins[FK_GPINS];
  int npins;
};

struct fk_func {
  char name[16];
  const char *groups[FK_MAXGROUPS];
  int ngroups;
  bool gpio;
};

struct fk_ctl {
  struct device dev;                 /* "pinctrl0" */
  struct module mod;
  struct pinctrl_pin_desc pins[FK_MAXPINS];
  char pin_names[FK_MAXPINS][12];
  const char *pin_name_of[FK_PINSPACE];   /* the name the core will give each pin */
  bool pin_exists[FK_PINSPACE];
  int npins;
  struct fk_group groups[FK_MAXGROUPS];
  int ngroups;
  struct fk_func funcs[FK_MAXFUNCS];
  int nfuncs;
  bool generic, has_is_gpio;
  struct pinctrl_ops pctlops;
  struct pinmux_ops pmxops;
  struct pinconf_ops confops;
  struct pinctrl_desc desc;
  struct pinctrl_dev *pctldev;

  /* what the driver saw */
  int req[FK_PINSPACE], gpio_req[FK_PINSPACE];
  int drv_errors;                    /* request twice / free of a free pin */
  const char *drv_error;
  int group_func[FK_MAXGROUPS];
  unsigned long pin_cfg[FK_PINSPACE];
  unsigned long group_cfg[FK_MAXGROUPS];
  int set_mux_calls, cfg_calls, req_calls;

  /* drawn failures (1-based call index, 0 = never) */
  int fail_set_mux_at, fail_cfg_at, fail_req_at;
};

static struct fk_ctl *fk;

static void fk_drv_error (const char *what)
{
  if (!fk->drv_errors)
    fk->drv_error = what;
  fk->drv_errors++;
}

/* ---- the driver's own tables ---- */

static int fk_get_groups_count (struct pinctrl_dev *pctldev) { return fk->ngroups; }
static const char *fk_get_group_name (struct pinctrl_dev *pctldev, unsigned int sel)
{
  return sel < (unsigned int) fk->ngroups ? fk->groups[sel].name : NULL;
}
static int fk_get_group_pins (struct pinctrl_dev *pctldev, unsigned int sel,
                              const unsigned int **pins, unsigned int *npins)
{
  if (sel >= (unsigned int) fk->ngroups)
    return -EINVAL;
  *pins = fk->groups[sel].pins;
  *npins = (unsigned int) fk->groups[sel].npins;
  return 0;
}
static int fk_get_functions_count (struct pinctrl_dev *pctldev) { return fk->nfuncs; }
static const char *fk_get_function_name (struct pinctrl_dev *pctldev, unsigned int sel)
{
  return sel < (unsigned int) fk->nfuncs ? fk->funcs[sel].name : NULL;
}
static int fk_get_function_groups (struct pinctrl_dev *pctldev, unsigned int sel,
                                   const char * const **groups, unsigned int *ngroups)
{
  if (sel >= (unsigned int) fk->nfuncs)
    return -EINVAL;
  *groups = fk->funcs[sel].groups;
  *ngroups = (unsigned int) fk->funcs[sel].ngroups;
  return 0;
}
static bool fk_function_is_gpio (struct pinctrl_dev *pctldev, unsigned int sel)
{
  return sel < (unsigned int) fk->nfuncs && fk->funcs[sel].gpio;
}

/* ---- driver ops that act on the "hardware" ---- */

static int fk_set_mux (struct pinctrl_dev *pctldev, unsigned int func, unsigned int group)
{
  fk->set_mux_calls++;
  if (fk->fail_set_mux_at && fk->set_mux_calls == fk->fail_set_mux_at)
    return -EIO;
  if (group < FK_MAXGROUPS)
    fk->group_func[group] = (int) func;
  return 0;
}
static int fk_request (struct pinctrl_dev *pctldev, unsigned int pin)
{
  fk->req_calls++;
  if (fk->fail_req_at && fk->req_calls == fk->fail_req_at)
    return -EBUSY;
  if (pin >= FK_PINSPACE)
    return -EINVAL;
  if (fk->req[pin])
    fk_drv_error ("request of a pin the driver already handed out");
  fk->req[pin] = 1;
  return 0;
}
static int fk_free (struct pinctrl_dev *pctldev, unsigned int pin)
{
  if (pin >= FK_PINSPACE)
    return -EINVAL;
  if (!fk->req[pin])
    fk_drv_error ("free of a pin that was not requested");
  fk->req[pin] = 0;
  return 0;
}
static int fk_gpio_request_enable (struct pinctrl_dev *pctldev, struct pinctrl_gpio_range *r,
                                   unsigned int pin)
{
  if (pin >= FK_PINSPACE)
    return -EINVAL;
  if (fk->gpio_req[pin])
    fk_drv_error ("gpio_request_enable twice");
  fk->gpio_req[pin] = 1;
  return 0;
}
static void fk_gpio_disable_free (struct pinctrl_dev *pctldev, struct pinctrl_gpio_range *r,
                                  unsigned int pin)
{
  if (pin >= FK_PINSPACE)
    return;
  if (!fk->gpio_req[pin])
    fk_drv_error ("gpio_disable_free of a pin not enabled as gpio");
  fk->gpio_req[pin] = 0;
}
static int fk_pin_config_get (struct pinctrl_dev *pctldev, unsigned int pin, unsigned long *config)
{
  if (pin >= FK_PINSPACE || !fk->pin_cfg[pin])
    return -EINVAL;
  *config = fk->pin_cfg[pin];
  return 0;
}
static int fk_pin_config_set (struct pinctrl_dev *pctldev, unsigned int pin,
                              unsigned long *configs, unsigned int n)
{
  fk->cfg_calls++;
  if (fk->fail_cfg_at && fk->cfg_calls == fk->fail_cfg_at)
    return -EIO;
  if (pin >= FK_PINSPACE || !n)
    return -EINVAL;
  fk->pin_cfg[pin] = configs[n - 1];
  return 0;
}
static int fk_group_config_set (struct pinctrl_dev *pctldev, unsigned int sel,
                                unsigned long *configs, unsigned int n)
{
  fk->cfg_calls++;
  if (fk->fail_cfg_at && fk->cfg_calls == fk->fail_cfg_at)
    return -EIO;
  if (sel >= FK_MAXGROUPS || !n)
    return -EINVAL;
  fk->group_cfg[sel] = configs[n - 1];
  return 0;
}

/* ---- drawing a controller ---- */

static void fk_draw (hegel_testcase *tc, struct fk_ctl *c)
{
  int i, j;
  bool used[FK_PINSPACE];

  memset (c, 0, sizeof *c);
  fk = c;
  c->dev.init_name = "pinctrl0";
  memset (used, 0, sizeof used);

  c->npins = hegel_draw_int (tc, 1, FK_MAXPINS);
  for (i = 0; i < c->npins; i++) {
    unsigned int num = (unsigned int) hegel_draw_int (tc, 0, FK_PINSPACE - 1);
    while (used[num])                    /* a collision takes the next free number */
      num = (num + 1) % FK_PINSPACE;
    used[num] = true;
    c->pins[i].number = num;
    c->pin_exists[num] = true;
    if (hegel_draw_int (tc, 0, 3) == 0) {
      c->pins[i].name = NULL;            /* the core names it "PIN<n>" */
      snprintf (c->pin_names[i], sizeof c->pin_names[i], "PIN%u", num);
    } else {
      snprintf (c->pin_names[i], sizeof c->pin_names[i], "P%c%u", 'A' + (int) (num / 16), num % 16);
      c->pins[i].name = c->pin_names[i];
    }
    c->pin_name_of[num] = c->pin_names[i];
  }

  c->ngroups = hegel_draw_int (tc, 1, FK_MAXGROUPS);
  for (i = 0; i < c->ngroups; i++) {
    struct fk_group *g = &c->groups[i];
    snprintf (g->name, sizeof g->name, "grp%d", i);
    g->npins = hegel_draw_int (tc, 1, FK_GPINS);
    for (j = 0; j < g->npins; j++) {
      unsigned int p = c->pins[hegel_draw_int (tc, 0, c->npins - 1)].number;
      int k, dup = 0;
      for (k = 0; k < j; k++)
        if (g->pins[k] == p)
          dup = 1;
      if (dup) {                         /* pins within one group are distinct: */
        g->npins = j;                    /* a repeat ends the group (j >= 1 here) */
        break;
      }
      g->pins[j] = p;
    }
  }

  c->nfuncs = hegel_draw_int (tc, 1, FK_MAXFUNCS);
  for (i = 0; i < c->nfuncs; i++) {
    struct fk_func *f = &c->funcs[i];
    snprintf (f->name, sizeof f->name, "func%d", i);
    f->ngroups = hegel_draw_int (tc, 1, c->ngroups);
    for (j = 0; j < f->ngroups; j++)
      f->groups[j] = c->groups[hegel_draw_int (tc, 0, c->ngroups - 1)].name;
    f->gpio = hegel_draw_int (tc, 0, 4) == 0;
  }

  c->generic = hegel_draw_bool (tc);
  c->has_is_gpio = hegel_draw_bool (tc);

  if (c->generic) {
    c->pctlops.get_groups_count = pinctrl_generic_get_group_count;
    c->pctlops.get_group_name = pinctrl_generic_get_group_name;
    c->pctlops.get_group_pins = pinctrl_generic_get_group_pins;
    c->pmxops.get_functions_count = pinmux_generic_get_function_count;
    c->pmxops.get_function_name = pinmux_generic_get_function_name;
    c->pmxops.get_function_groups = pinmux_generic_get_function_groups;
    if (c->has_is_gpio)
      c->pmxops.function_is_gpio = pinmux_generic_function_is_gpio;
  } else {
    c->pctlops.get_groups_count = fk_get_groups_count;
    c->pctlops.get_group_name = fk_get_group_name;
    c->pctlops.get_group_pins = fk_get_group_pins;
    c->pmxops.get_functions_count = fk_get_functions_count;
    c->pmxops.get_function_name = fk_get_function_name;
    c->pmxops.get_function_groups = fk_get_function_groups;
    if (c->has_is_gpio)
      c->pmxops.function_is_gpio = fk_function_is_gpio;
  }
  c->pmxops.set_mux = fk_set_mux;
  c->pmxops.request = fk_request;
  c->pmxops.free = fk_free;
  c->pmxops.gpio_request_enable = fk_gpio_request_enable;
  c->pmxops.gpio_disable_free = fk_gpio_disable_free;
  c->pmxops.strict = hegel_draw_bool (tc);
  c->confops.is_generic = true;
  c->confops.pin_config_get = fk_pin_config_get;
  c->confops.pin_config_set = fk_pin_config_set;
  c->confops.pin_config_group_set = fk_group_config_set;

  c->desc.name = "fk-pinctrl";
  c->desc.pins = c->pins;
  c->desc.npins = (unsigned int) c->npins;
  c->desc.pctlops = &c->pctlops;
  c->desc.pmxops = &c->pmxops;
  c->desc.confops = &c->confops;
  c->desc.owner = &c->mod;
}

/* Register the drawn controller (and, generic variant, its groups and
** functions) without claiming hogs; returns the register_and_init error. */
static int fk_register (struct fk_ctl *c)
{
  int ret, i;
  ret = pinctrl_register_and_init (&c->desc, &c->dev, c, &c->pctldev);
  if (ret)
    return ret;
  if (c->generic) {
    for (i = 0; i < c->ngroups; i++) {
      ret = pinctrl_generic_add_group (c->pctldev, c->groups[i].name, c->groups[i].pins,
                                       c->groups[i].npins, NULL);
      if (ret < 0)
        return ret;
    }
    for (i = 0; i < c->nfuncs; i++) {
      struct pinfunction pf = {
        .name = c->funcs[i].name,
        .groups = c->funcs[i].groups,
        .ngroups = (size_t) c->funcs[i].ngroups,
        .flags = c->funcs[i].gpio ? PINFUNCTION_FLAG_GPIO : 0,
      };
      ret = pinmux_generic_add_pinfunction (c->pctldev, &pf, NULL);
      if (ret < 0)
        return ret;
    }
  }
  return 0;
}

/* The pins of group selector `sel` as the core sees them. */
static int fk_group_pins (struct fk_ctl *c, unsigned int sel, const unsigned int **pins,
                          unsigned int *npins)
{
  return c->pctlops.get_group_pins (c->pctldev, sel, pins, npins);
}

#endif /* PC_CORE_HARNESS_H */
