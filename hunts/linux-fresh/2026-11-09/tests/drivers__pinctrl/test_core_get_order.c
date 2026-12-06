/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* pinctrl_get must not depend on the ORDER of a device's map entries.
** Differential: the same set of maps for one consumer (valid mux / config
** entries, plus possibly an invalid one: unknown function, group or pin,
** group not in the function), registered once as drawn and once rotated,
** each time on a fresh core state (a fresh fork per case; the first table
** is unregistered before the second).  Both pinctrl_get calls must agree:
** both succeed with the same states holding the same number of settings,
** or both fail with the same error.  create_pinctrl's comment says errors
** are accumulated ("to see if we end up with an -EPROBE_DEFER later"), but
** each add_setting result overwrites the previous one. */
#include "pc_core_harness.h"

struct outcome {
  int ret;
  int nstates;
  int nsettings[3];
};

static const char * const statenames[] = { "default", "sleep", "idle" };

static void get_once (hegel_testcase *tc, struct fk_ctl *c, struct pinctrl_map *maps, int n,
                      struct outcome *o)
{
  struct device dev = { .init_name = "dev0" };
  struct pinctrl *p;
  int i, ret;
  memset (o, 0, sizeof *o);
  ret = pinctrl_register_mappings (maps, (unsigned int) n);
  HEGEL_ASSERT (ret == 0, "register_mappings failed: %d", ret);
  p = pinctrl_get (&dev);
  if (IS_ERR (p)) {
    o->ret = (int) PTR_ERR (p);
  } else {
    struct pinctrl_state *st;
    list_for_each_entry (st, &p->states, node) {
      struct pinctrl_setting *s;
      for (i = 0; i < 3; i++)
        if (!strcmp (st->name, statenames[i])) {
          list_for_each_entry (s, &st->settings, node)
            o->nsettings[i]++;
        }
      o->nstates++;
    }
    pinctrl_put (p);
  }
  pinctrl_unregister_mappings (maps);
}

static void test_order (hegel_testcase *tc)
{
  struct fk_ctl *c = hegel_alloc (tc, sizeof *c);
  struct pinctrl_map *a, *b;
  struct outcome oa, ob;
  int n, i, rot, ret;
  char buf[200];

  pc_world_reset ();
  fk_draw (tc, c);
  ret = fk_register (c);
  HEGEL_ASSERT (ret == 0, "register failed: %d", ret);
  ret = pinctrl_enable (c->pctldev);
  HEGEL_ASSERT (ret == 0, "enable failed: %d", ret);

  n = hegel_draw_int (tc, 2, 6);
  a = hegel_alloc (tc, sizeof *a * (size_t) n);
  b = hegel_alloc (tc, sizeof *b * (size_t) n);
  for (i = 0; i < n; i++) {
    struct pinctrl_map *m = &a[i];
    int kind = hegel_draw_int (tc, 0, 3);
    m->dev_name = "dev0";
    m->name = statenames[hegel_draw_int (tc, 0, 2)];
    m->ctrl_dev_name = "pinctrl0";
    if (kind <= 1) {
      int f = hegel_draw_int (tc, 0, c->nfuncs);
      m->type = PIN_MAP_TYPE_MUX_GROUP;
      m->data.mux.function = f < c->nfuncs ? c->funcs[f].name : "nofunc";
      m->data.mux.group = (f < c->nfuncs && kind == 0)
                          ? c->funcs[f].groups[hegel_draw_int (tc, 0, c->funcs[f].ngroups - 1)]
                          : NULL;
    } else {
      unsigned long *cfg = hegel_alloc (tc, sizeof *cfg);
      int k = hegel_draw_int (tc, 0, c->npins);
      cfg[0] = 0x1234;
      m->type = PIN_MAP_TYPE_CONFIGS_PIN;
      m->data.configs.group_or_pin = k < c->npins ? c->pin_names[k] : "NOPIN";
      m->data.configs.configs = cfg;
      m->data.configs.num_configs = 1;
    }
  }
  rot = hegel_draw_int (tc, 1, n - 1);
  for (i = 0; i < n; i++)
    b[i] = a[(i + rot) % n];

  get_once (tc, c, a, n, &oa);
  get_once (tc, c, b, n, &ob);
  snprintf (buf, sizeof buf, "%d maps, rotated by %d: as drawn ret %d (%d states), rotated ret %d "
            "(%d states)", n, rot, oa.ret, oa.nstates, ob.ret, ob.nstates);
  hegel_note (tc, buf);

  HEGEL_ASSERT (oa.ret == ob.ret, "pinctrl_get depends on map order: %d as drawn, %d rotated",
                oa.ret, ob.ret);
  if (oa.ret == 0)
    for (i = 0; i < 3; i++)
      HEGEL_ASSERT (oa.nsettings[i] == ob.nsettings[i],
                    "state '%s' has %d settings as drawn, %d rotated", statenames[i],
                    oa.nsettings[i], ob.nsettings[i]);

  pinctrl_unregister (c->pctldev);
  pc_device_release (&c->dev);
  HEGEL_ASSERT (pc_w.live == 0, "%ld allocations alive at the end", pc_w.live);
}

int main (void)
{
  hegel_run_test_n (test_order, 1000);
  return 0;
}
