/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for the DT side of the pinctrl core: pinctrl-utils.c and
** pinconf-generic.c (CONFIG_OF, CONFIG_GENERIC_PINCONF, no debugfs), plus a
** fake device tree built from draws, and a model of the generic pinconf
** DT parser (parse_fw_cfg) to compare against. */
#ifndef PC_DT_HARNESS_H
#define PC_DT_HARNESS_H

#define CONFIG_PINCTRL 1
#define CONFIG_OF 1
#define CONFIG_PINMUX 1
#define CONFIG_PINCONF 1
#define CONFIG_GENERIC_PINCONF 1

#include "hegel_c.h"
#include "pc_world.h"
#include PC_UTILS_C
#include PC_PINCONF_GENERIC_C

#define PC_NDT ((int) ARRAY_SIZE (dt_params))

/* ---- fake device tree (case memory: the kernel never frees DT nodes) ---- */

static struct device_node *pc_node_new (hegel_testcase *tc, const char *name)
{
  struct device_node *np = hegel_alloc (tc, sizeof *np);
  np->name = name;
  np->full_name = name;
  np->available = true;
  return np;
}

static void pc_prop_add (hegel_testcase *tc, struct device_node *np, const char *name,
                         const void *val, int len)
{
  struct property *p = hegel_alloc (tc, sizeof *p), **pp;
  p->name = (char *) name;
  p->length = len;
  p->value = hegel_alloc (tc, (size_t) len + 1);   /* never NULL, like an unflattened DT */
  if (len)
    memcpy (p->value, val, (size_t) len);
  for (pp = &np->properties; *pp; pp = &(*pp)->next)
    ;
  *pp = p;
}

static void pc_prop_bool (hegel_testcase *tc, struct device_node *np, const char *name)
{
  pc_prop_add (tc, np, name, "", 0);
}

static void pc_prop_u32s (hegel_testcase *tc, struct device_node *np, const char *name,
                          const u32 *v, int n)
{
  pc_prop_add (tc, np, name, v, 4 * n);
}

static void pc_prop_strings (hegel_testcase *tc, struct device_node *np, const char *name,
                             const char * const *s, int n)
{
  int len = 0, i;
  char *buf;
  for (i = 0; i < n; i++)
    len += (int) strlen (s[i]) + 1;
  buf = hegel_alloc (tc, (size_t) len + 1);
  len = 0;
  for (i = 0; i < n; i++) {
    size_t l = strlen (s[i]) + 1;
    memcpy (buf + len, s[i], l);
    len += (int) l;
  }
  pc_prop_add (tc, np, name, buf, len);
}

static void pc_child_add (struct device_node *parent, struct device_node *child)
{
  struct device_node **pp;
  child->parent = parent;
  for (pp = &parent->child; *pp; pp = &(*pp)->sibling)
    ;
  *pp = child;
}

/* ---- drawn generic-pinconf properties and the parser model ---- */

enum { PC_P_ABSENT, PC_P_BOOL, PC_P_U32, PC_P_SHORT, PC_P_TWO_CELLS, PC_P_STRING };

struct pc_prop_plan {
  int kind;
  u32 val;          /* cell 0 for U32 / TWO_CELLS; string index for STRING */
};

/* A custom parameter table, the shape drivers pass in desc->custom_params:
** params from PIN_CONFIG_END + 1, some with a list of string values. */
#define PC_MAX_CUSTOM 4
static const char * const pc_custom_values[] = { "slow", "medium", "fast" };
static const char * const pc_custom_names[PC_MAX_CUSTOM] = {
  "vendor,strength", "vendor,mode", "vendor,delay", "vendor,speed",
};

struct pc_custom {
  int n;
  struct pinconf_generic_params params[PC_MAX_CUSTOM];
};

static void pc_draw_custom (hegel_testcase *tc, struct pc_custom *c, int max)
{
  int i;
  memset (c, 0, sizeof *c);
  c->n = hegel_draw_int (tc, 0, max);
  for (i = 0; i < c->n; i++) {
    struct pinconf_generic_params p = {
      .property = pc_custom_names[i],
      .param = (enum pin_config_param) (PIN_CONFIG_END + 1 + i),
      .default_value = (u32) hegel_draw_int (tc, 0, 3),
      .values = NULL,
      .num_values = 0,
    };
    if (hegel_draw_int (tc, 0, 2) == 0) {
      p.values = pc_custom_values;
      p.num_values = ARRAY_SIZE (pc_custom_values);
    }
    memcpy (&c->params[i], &p, sizeof p);
  }
}

static u32 pc_draw_value (hegel_testcase *tc)
{
  switch (hegel_draw_int (tc, 0, 3)) {
  case 0:  return (u32) hegel_draw_int (tc, 0, 3);
  case 1:  return (u32) hegel_draw_int (tc, 0, 100000);
  case 2:  return (u32) hegel_draw_i64 (tc, 0, 0xffffff);
  default: return (u32) hegel_draw_i64 (tc, 0, UINT32_MAX);
  }
}

/* Put one drawn property per table entry (mostly absent) on np. */
static void pc_draw_props (hegel_testcase *tc, struct device_node *np,
                           const struct pinconf_generic_params *params, int count,
                           struct pc_prop_plan *plan, int absent_weight)
{
  int i;
  for (i = 0; i < count; i++) {
    const struct pinconf_generic_params *par = &params[i];
    int k = hegel_draw_int (tc, 0, absent_weight + 4);
    struct pc_prop_plan *pl = &plan[i];
    pl->kind = PC_P_ABSENT;
    pl->val = 0;
    if (k < absent_weight)
      continue;
    k -= absent_weight;
    if (par->values && par->num_values) {
      /* a string property: one of the values, or an unknown string */
      int idx = hegel_draw_int (tc, 0, (int) par->num_values);
      const char *s = idx < (int) par->num_values ? par->values[idx] : "bogus";
      pl->kind = PC_P_STRING;
      pl->val = (u32) idx;
      pc_prop_strings (tc, np, par->property, &s, 1);
      continue;
    }
    switch (k) {
    case 0:
    case 1:
      pl->kind = PC_P_BOOL;
      pc_prop_bool (tc, np, par->property);
      break;
    case 2: {
      u32 v = pc_draw_value (tc);
      pl->kind = PC_P_U32;
      pl->val = v;
      pc_prop_u32s (tc, np, par->property, &v, 1);
      break;
    }
    case 3: {
      u16 half = (u16) hegel_draw_int (tc, 0, 0xffff);
      pl->kind = PC_P_SHORT;
      pc_prop_add (tc, np, par->property, &half, 2);
      break;
    }
    default: {
      u32 v[2];
      v[0] = pc_draw_value (tc);
      v[1] = pc_draw_value (tc);
      pl->kind = PC_P_TWO_CELLS;
      pl->val = v[0];
      pc_prop_u32s (tc, np, par->property, v, 2);
      break;
    }
    }
  }
}

/* The documented parser behaviour: every present property in table order
** yields (param, value), where value is the property's first cell, or the
** table default when it has none (boolean / too short), or the index of a
** matching string; a missing string value is skipped, an unknown one is
** -ENOENT for the whole parse; a generic param set twice is -EINVAL. */
struct pc_expect {
  int ret;
  int n;
  u32 param[64];
  u32 val[64];
};

static int pc_model_table (const struct pinconf_generic_params *params, int count,
                           const struct pc_prop_plan *plan, struct pc_expect *e)
{
  bool seen[256];
  int i;
  memset (seen, 0, sizeof seen);
  for (i = 0; i < count; i++) {
    const struct pinconf_generic_params *par = &params[i];
    u32 v;
    switch (plan[i].kind) {
    case PC_P_ABSENT:
      continue;
    case PC_P_STRING:
      if (plan[i].val >= par->num_values)
        return -ENOENT;
      v = plan[i].val;
      break;
    case PC_P_U32:
    case PC_P_TWO_CELLS:
      v = plan[i].val;
      break;
    default:
      v = par->default_value;
      break;
    }
    if ((unsigned int) par->param <= (unsigned int) count) {
      if (seen[par->param])
        return -EINVAL;
      seen[par->param] = true;
    }
    e->param[e->n] = (u32) par->param;
    e->val[e->n] = v;
    e->n++;
  }
  return 0;
}

static void pc_model_parse (const struct pc_prop_plan *dt_plan, const struct pc_custom *c,
                            const struct pc_prop_plan *c_plan, struct pc_expect *e)
{
  memset (e, 0, sizeof *e);
  e->ret = pc_model_table (dt_params, PC_NDT, dt_plan, e);
  if (e->ret)
    return;
  if (c && c->n)
    e->ret = pc_model_table (c->params, c->n, c_plan, e);
}

/* a pinctrl_dev carrying the custom table, as parse_dt_config reads it */
struct pc_dt_ctl {
  struct pinctrl_desc desc;
  struct pinctrl_dev pctldev;
  struct device dev;
};

static void pc_dt_ctl_init (struct pc_dt_ctl *ctl, const struct pc_custom *c)
{
  memset (ctl, 0, sizeof *ctl);
  ctl->dev.init_name = "pinctrl-fake";
  ctl->desc.name = "pinctrl-fake";
  if (c) {
    ctl->desc.num_custom_params = (unsigned int) c->n;
    ctl->desc.custom_params = c->n ? c->params : NULL;
  }
  ctl->pctldev.desc = &ctl->desc;
  ctl->pctldev.dev = &ctl->dev;
}

#endif /* PC_DT_HARNESS_H */
