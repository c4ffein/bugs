/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The generic pin-function store (pinmux.c, CONFIG_GENERIC_PINMUX_FUNCTIONS)
** against a model, through any sequence of pinmux_generic_add_pinfunction /
** pinmux_generic_add_function / pinmux_generic_remove_function:
**   - a new name gets a selector whose name, groups and gpio flag read back
**     (get_function_name / get_function_groups / function_is_gpio /
**     get_function); a present name returns its selector, adds nothing;
**   - remove of a live selector is 0 and the function is gone, of a dead
**     one -ENOENT;
**   - get_function_count is the number of live functions, and every live
**     function is found by name through the pinmux ops (the core maps
**     function names with pinmux_func_name_to_selector, iterating
**     0..count-1);
**   - remove gives back all the device-managed memory the add took (the
**     descriptor AND its copy of the struct pinfunction).
** Also: with allocations failing on a drawn call, add returns -ENOMEM and
** leaves the store unchanged. */
#include "pc_core_harness.h"

#define NNAMES 6
static const char * const fnames[NNAMES] = { "uart", "i2c", "spi", "pwm", "gpio", "jtag" };
static const char * const fgroups[] = { "g0", "g1", "g2" };

static void test_functions (hegel_testcase *tc)
{
  struct fk_ctl *c = hegel_alloc (tc, sizeof *c);
  int sel_of[NNAMES], ngrp_of[NNAMES];
  bool gpio_of[NNAMES];
  int nlive = 0, nops, op, i, ret;
  char buf[160];

  pc_world_reset ();
  fk_draw (tc, c);
  c->generic = true;
  c->pmxops.get_functions_count = pinmux_generic_get_function_count;
  c->pmxops.get_function_name = pinmux_generic_get_function_name;
  c->pmxops.get_function_groups = pinmux_generic_get_function_groups;
  c->pmxops.function_is_gpio = pinmux_generic_function_is_gpio;
  ret = pinctrl_register_and_init (&c->desc, &c->dev, c, &c->pctldev);
  HEGEL_ASSERT (ret == 0, "register_and_init failed: %d", ret);
  for (i = 0; i < NNAMES; i++)
    sel_of[i] = -1;

  nops = hegel_draw_int (tc, 1, 30);
  for (op = 0; op < nops; op++) {
    if (hegel_draw_int (tc, 0, 2) != 0) {
      int k = hegel_draw_int (tc, 0, NNAMES - 1);
      int ng = hegel_draw_int (tc, 1, 3);
      bool gpio = hegel_draw_bool (tc);
      bool failing = hegel_draw_int (tc, 0, 5) == 0;
      int devres_before = pc_devres_count (&c->dev);
      if (failing)
        pc_w.fail_at = pc_w.allocs + hegel_draw_int (tc, 1, 2);
      if (hegel_draw_bool (tc)) {
        struct pinfunction pf = {
          .name = fnames[k], .groups = fgroups, .ngroups = (size_t) ng,
          .flags = gpio ? PINFUNCTION_FLAG_GPIO : 0,
        };
        ret = pinmux_generic_add_pinfunction (c->pctldev, &pf, NULL);
      } else {
        gpio = false;
        ret = pinmux_generic_add_function (c->pctldev, fnames[k], fgroups, (unsigned int) ng, NULL);
      }
      pc_w.fail_at = 0;
      snprintf (buf, sizeof buf, "op %d: add %s (%d groups, gpio %d%s) -> %d (model selector %d)",
                op, fnames[k], ng, gpio, failing ? ", allocation fails" : "", ret, sel_of[k]);
      hegel_note (tc, buf);
      if (sel_of[k] >= 0) {
        HEGEL_ASSERT (ret == sel_of[k], "re-adding live %s returned %d, its selector is %d",
                      fnames[k], ret, sel_of[k]);
      } else if (ret == -ENOMEM && failing) {
        HEGEL_ASSERT (pinmux_generic_get_function_count (c->pctldev) == nlive,
                      "failed add changed the count");
      } else {
        const char * const *groups;
        unsigned int n = 0;
        HEGEL_ASSERT (ret >= 0, "adding new function %s failed: %d", fnames[k], ret);
        for (i = 0; i < NNAMES; i++)
          HEGEL_ASSERT (sel_of[i] != ret, "new function %s got selector %d, which %s holds",
                        fnames[k], ret, fnames[i]);
        sel_of[k] = ret;
        ngrp_of[k] = ng;
        gpio_of[k] = gpio;
        nlive++;
        HEGEL_ASSERT (pinmux_generic_get_function_name (c->pctldev, (unsigned int) ret) != NULL
                      && !strcmp (pinmux_generic_get_function_name (c->pctldev, (unsigned int) ret),
                                  fnames[k]), "selector %d does not name %s", ret, fnames[k]);
        HEGEL_ASSERT (pinmux_generic_get_function_groups (c->pctldev, (unsigned int) ret, &groups, &n) == 0
                      && (int) n == ng && groups == fgroups, "selector %d groups wrong", ret);
        HEGEL_ASSERT (pinmux_generic_function_is_gpio (c->pctldev, (unsigned int) ret) == gpio,
                      "selector %d gpio flag wrong", ret);
        HEGEL_ASSERT (pinmux_generic_get_function (c->pctldev, (unsigned int) ret) != NULL,
                      "get_function(%d) NULL", ret);
        (void) devres_before;
      }
    } else {
      int s = hegel_draw_int (tc, 0, NNAMES), live = -1;
      int devres_before = pc_devres_count (&c->dev);
      for (i = 0; i < NNAMES; i++)
        if (sel_of[i] == s)
          live = i;
      ret = pinmux_generic_remove_function (c->pctldev, (unsigned int) s);
      snprintf (buf, sizeof buf, "op %d: remove selector %d (%s) -> %d", op, s,
                live >= 0 ? fnames[live] : "dead", ret);
      hegel_note (tc, buf);
      if (live >= 0) {
        HEGEL_ASSERT (ret == 0, "removing live selector %d returned %d", s, ret);
        sel_of[live] = -1;
        nlive--;
        HEGEL_ASSERT (devres_before - pc_devres_count (&c->dev) == 2,
                      "remove gave back %d devres allocations, add takes 2 (descriptor + "
                      "pinfunction copy)", devres_before - pc_devres_count (&c->dev));
      } else {
        HEGEL_ASSERT (ret == -ENOENT, "removing dead selector %d returned %d", s, ret);
      }
    }

    HEGEL_ASSERT (pinmux_generic_get_function_count (c->pctldev) == nlive,
                  "after op %d: function count %d, %d live", op,
                  pinmux_generic_get_function_count (c->pctldev), nlive);
    for (i = 0; i < NNAMES; i++) {
      int found = pinmux_func_name_to_selector (c->pctldev, fnames[i]);
      if (sel_of[i] >= 0)
        HEGEL_ASSERT (found == sel_of[i], "after op %d: live function %s (selector %d) looked "
                      "up as %d", op, fnames[i], sel_of[i], found);
      else
        HEGEL_ASSERT (found < 0, "after op %d: removed function %s found at %d", op, fnames[i],
                      found);
    }
  }
  (void) ngrp_of;
  (void) gpio_of;

  pinctrl_unregister (c->pctldev);
  pc_device_release (&c->dev);
  HEGEL_ASSERT (pc_w.live == 0, "%ld allocations alive after unregister + release", pc_w.live);
}

int main (void)
{
  hegel_run_test_n (test_functions, 1000);
  return 0;
}
