/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* pinconf_generic_dt_node_to_map on a drawn config node and its children
** (some disabled): the map table must hold, for the node itself and then
** each AVAILABLE child in order, for each string of its "pins" list (else
** its "groups" list; a node with neither is skipped): first a MUX_GROUP
** entry (group, function) if the node has "function", then a configs entry
** of the requested type (or CONFIGS_PIN / CONFIGS_GROUP inferred from
** pins / groups when PIN_MAP_TYPE_INVALID is passed) carrying exactly the
** node's parsed configs, each entry with its own copy.  A node whose
** configs don't parse fails the whole call, and then nothing stays
** allocated.  pinconf_generic_dt_free_map frees everything. */
#include "pc_dt_harness.h"

#define MAXN 5
static const char * const pin_names[] = { "PA0", "PA1", "PB7", "PC12", "GPIO_42", "sda" };
static const char * const grp_names[] = { "uart0_grp", "i2c1_grp", "spi_grp", "pwm3" };
static const char * const fn_names[] = { "uart", "i2c", "gpio" };

struct node_plan {
  struct device_node *np;
  int target;                /* 0 none, 1 pins, 2 groups */
  int nstr;
  const char *str[6];
  const char *function;
  struct pc_expect cfg;
};

static void draw_node (hegel_testcase *tc, struct node_plan *pl, const char *name)
{
  struct pc_prop_plan plan[64];
  int i, k;
  memset (pl, 0, sizeof *pl);
  pl->np = pc_node_new (tc, name);
  pl->target = hegel_draw_int (tc, 0, 2);
  if (pl->target) {
    const char * const *pool = pl->target == 1 ? pin_names : grp_names;
    int npool = pl->target == 1 ? (int) ARRAY_SIZE (pin_names) : (int) ARRAY_SIZE (grp_names);
    pl->nstr = hegel_draw_int (tc, 1, 4);
    for (i = 0; i < pl->nstr; i++)
      pl->str[i] = pool[hegel_draw_int (tc, 0, npool - 1)];
    pc_prop_strings (tc, pl->np, pl->target == 1 ? "pins" : "groups", pl->str, pl->nstr);
  }
  k = hegel_draw_int (tc, 0, (int) ARRAY_SIZE (fn_names));
  if (k < (int) ARRAY_SIZE (fn_names)) {
    pl->function = fn_names[k];
    pc_prop_strings (tc, pl->np, "function", &pl->function, 1);
  }
  pc_draw_props (tc, pl->np, dt_params, PC_NDT, plan, 40);
  pc_model_parse (plan, NULL, NULL, &pl->cfg);
}

static void test_node_to_map (hegel_testcase *tc)
{
  struct node_plan nodes[MAXN];
  struct pc_dt_ctl ctl;
  struct pinctrl_map *map = NULL;
  unsigned int num_maps = 0, m = 0;
  int nchild, i, j, ret, expect_ret = 0;
  enum pinctrl_map_type type;
  char buf[200];

  pc_world_reset ();
  pc_dt_ctl_init (&ctl, NULL);
  draw_node (tc, &nodes[0], "uart0-default");
  nchild = hegel_draw_int (tc, 0, MAXN - 1);
  for (i = 1; i <= nchild; i++) {
    static const char * const cn[] = { "c1", "c2", "c3", "c4" };
    draw_node (tc, &nodes[i], cn[i - 1]);
    nodes[i].np->available = hegel_draw_int (tc, 0, 3) != 0;
    pc_child_add (nodes[0].np, nodes[i].np);
  }
  switch (hegel_draw_int (tc, 0, 2)) {
  case 0:  type = PIN_MAP_TYPE_INVALID; break;
  case 1:  type = PIN_MAP_TYPE_CONFIGS_PIN; break;
  default: type = PIN_MAP_TYPE_CONFIGS_GROUP; break;
  }
  for (i = 0; i <= nchild; i++)
    if (nodes[i].target && (i == 0 || nodes[i].np->available) && nodes[i].cfg.ret && !expect_ret)
      expect_ret = nodes[i].cfg.ret;

  ret = pinconf_generic_dt_node_to_map (&ctl.pctldev, nodes[0].np, &map, &num_maps, type);
  snprintf (buf, sizeof buf, "%d children, type %d: ret %d (expected %d), %u maps", nchild,
            (int) type, ret, expect_ret, num_maps);
  hegel_note (tc, buf);
  HEGEL_ASSERT (ret == expect_ret, "node_to_map returned %d, expected %d", ret, expect_ret);

  if (ret == 0) {
    for (i = 0; i <= nchild; i++) {
      struct node_plan *pl = &nodes[i];
      enum pinctrl_map_type t = type;
      if (!pl->target || (i > 0 && !pl->np->available))
        continue;
      if (t == PIN_MAP_TYPE_INVALID)
        t = pl->target == 1 ? PIN_MAP_TYPE_CONFIGS_PIN : PIN_MAP_TYPE_CONFIGS_GROUP;
      for (j = 0; j < pl->nstr; j++) {
        if (pl->function) {
          HEGEL_ASSERT (m < num_maps, "map table ends at %u, node %d string %d needs a mux entry",
                        num_maps, i, j);
          HEGEL_ASSERT (map[m].type == PIN_MAP_TYPE_MUX_GROUP
                        && !strcmp (map[m].data.mux.group, pl->str[j])
                        && !strcmp (map[m].data.mux.function, pl->function),
                        "map %u: expected mux %s/%s, got type %d", m, pl->str[j], pl->function,
                        (int) map[m].type);
          m++;
        }
        if (pl->cfg.n) {
          int c;
          HEGEL_ASSERT (m < num_maps, "map table ends at %u, node %d string %d needs configs",
                        num_maps, i, j);
          HEGEL_ASSERT (map[m].type == t && !strcmp (map[m].data.configs.group_or_pin, pl->str[j]),
                        "map %u: expected configs type %d for %s, got type %d", m, (int) t,
                        pl->str[j], (int) map[m].type);
          HEGEL_ASSERT ((int) map[m].data.configs.num_configs == pl->cfg.n,
                        "map %u: %u configs, node has %d", m, map[m].data.configs.num_configs,
                        pl->cfg.n);
          for (c = 0; c < pl->cfg.n; c++)
            HEGEL_ASSERT (pinconf_to_config_param (map[m].data.configs.configs[c])
                          == pl->cfg.param[c], "map %u config %d param", m, c);
          for (c = 0; c < (int) m; c++)
            if (map[c].type == PIN_MAP_TYPE_CONFIGS_PIN || map[c].type == PIN_MAP_TYPE_CONFIGS_GROUP)
              HEGEL_ASSERT (map[c].data.configs.configs != map[m].data.configs.configs,
                            "maps %d and %u share one configs array (double free)", c, m);
          m++;
        }
      }
    }
    HEGEL_ASSERT (m == num_maps, "%u maps, the contract gives %u", num_maps, m);
    pinconf_generic_dt_free_map (&ctl.pctldev, map, num_maps);
  }
  HEGEL_ASSERT (pc_w.live == 0, "%ld allocations leaked (ret %d)", pc_w.live, ret);
  HEGEL_ASSERT (pc_w.warns == 0, "WARN: %s", pc_w.warn_site);
}

int main (void)
{
  hegel_run_test_n (test_node_to_map, 1500);
  return 0;
}
