/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* The generic pin-group store (core.c, CONFIG_GENERIC_PINCTRL_GROUPS)
** against a model, through any sequence of pinctrl_generic_add_group /
** pinctrl_generic_remove_group on any selector:
**   - adding a name not present returns a selector s >= 0 whose name and
**     pins read back (get_group_name / get_group_pins / get_group) and that
**     pinctrl_get_group_selector(name) finds; adding a present name returns
**     its selector and adds nothing;
**   - removing a live selector returns 0, and the name is then gone;
**     removing a dead one returns -ENOENT;
**   - get_group_count equals the number of live groups, and every live
**     group is reachable by name (lookups iterate 0..count-1, so the
**     selectors in use must stay a prefix of the naturals or lookups miss);
**   - add + remove gives back the device-managed memory it took.
** Drivers built on the generic helpers (pinctrl-generic.c, and many DT
** parsers) remove groups on error paths. */
#include "pc_core_harness.h"

#define NNAMES 8
static const char * const gnames[NNAMES] = { "ga", "gb", "gc", "gd", "ge", "gf", "gg", "gh" };
static const unsigned int gpins[NNAMES][2] = {
  { 0, 1 }, { 2, 3 }, { 4, 5 }, { 6, 7 }, { 8, 9 }, { 10, 11 }, { 12, 13 }, { 14, 15 },
};

static void test_groups (hegel_testcase *tc)
{
  struct fk_ctl *c = hegel_alloc (tc, sizeof *c);
  int sel_of[NNAMES];                  /* model: selector of each live name, -1 if none */
  int nlive = 0, nops, op, i, ret;
  char buf[160];

  pc_world_reset ();
  fk_draw (tc, c);
  c->generic = true;                   /* generic group ops, no groups yet */
  c->pctlops.get_groups_count = pinctrl_generic_get_group_count;
  c->pctlops.get_group_name = pinctrl_generic_get_group_name;
  c->pctlops.get_group_pins = pinctrl_generic_get_group_pins;
  c->ngroups = 0;
  c->desc.pmxops = NULL;
  ret = pinctrl_register_and_init (&c->desc, &c->dev, c, &c->pctldev);
  HEGEL_ASSERT (ret == 0, "register_and_init failed: %d", ret);
  for (i = 0; i < NNAMES; i++)
    sel_of[i] = -1;

  nops = hegel_draw_int (tc, 1, 30);
  for (op = 0; op < nops; op++) {
    if (hegel_draw_int (tc, 0, 2) != 0) {
      int k = hegel_draw_int (tc, 0, NNAMES - 1);
      int devres_before = pc_devres_count (&c->dev);
      ret = pinctrl_generic_add_group (c->pctldev, gnames[k], gpins[k], 2, NULL);
      snprintf (buf, sizeof buf, "op %d: add %s -> %d (model selector %d)", op, gnames[k], ret,
                sel_of[k]);
      hegel_note (tc, buf);
      if (sel_of[k] >= 0) {
        HEGEL_ASSERT (ret == sel_of[k], "re-adding live %s returned %d, its selector is %d",
                      gnames[k], ret, sel_of[k]);
        HEGEL_ASSERT (pc_devres_count (&c->dev) == devres_before, "re-add allocated");
      } else {
        const unsigned int *pins;
        unsigned int np = 0;
        HEGEL_ASSERT (ret >= 0, "adding new group %s failed: %d", gnames[k], ret);
        for (i = 0; i < NNAMES; i++)
          HEGEL_ASSERT (sel_of[i] != ret, "new group %s got selector %d, which %s holds",
                        gnames[k], ret, gnames[i]);
        sel_of[k] = ret;
        nlive++;
        HEGEL_ASSERT (pinctrl_generic_get_group_name (c->pctldev, (unsigned int) ret) != NULL
                      && !strcmp (pinctrl_generic_get_group_name (c->pctldev, (unsigned int) ret),
                                  gnames[k]), "selector %d does not name %s", ret, gnames[k]);
        HEGEL_ASSERT (pinctrl_generic_get_group_pins (c->pctldev, (unsigned int) ret, &pins, &np) == 0
                      && np == 2 && pins[0] == gpins[k][0], "selector %d pins wrong", ret);
        HEGEL_ASSERT (pinctrl_generic_get_group (c->pctldev, (unsigned int) ret) != NULL,
                      "get_group(%d) NULL", ret);
      }
    } else {
      int s = hegel_draw_int (tc, 0, NNAMES), live = -1;
      int devres_before = pc_devres_count (&c->dev);
      for (i = 0; i < NNAMES; i++)
        if (sel_of[i] == s)
          live = i;
      ret = pinctrl_generic_remove_group (c->pctldev, (unsigned int) s);
      snprintf (buf, sizeof buf, "op %d: remove selector %d (%s) -> %d", op, s,
                live >= 0 ? gnames[live] : "dead", ret);
      hegel_note (tc, buf);
      if (live >= 0) {
        HEGEL_ASSERT (ret == 0, "removing live selector %d returned %d", s, ret);
        HEGEL_ASSERT (pc_devres_count (&c->dev) == devres_before - 1,
                      "remove gave back %d devres entries, the add took 1",
                      devres_before - pc_devres_count (&c->dev));
        sel_of[live] = -1;
        nlive--;
      } else {
        HEGEL_ASSERT (ret == -ENOENT, "removing dead selector %d returned %d", s, ret);
      }
    }

    HEGEL_ASSERT (pinctrl_generic_get_group_count (c->pctldev) == nlive,
                  "after op %d: group count %d, %d live groups", op,
                  pinctrl_generic_get_group_count (c->pctldev), nlive);
    for (i = 0; i < NNAMES; i++) {
      int found = pinctrl_get_group_selector (c->pctldev, gnames[i]);
      if (sel_of[i] >= 0)
        HEGEL_ASSERT (found == sel_of[i], "after op %d: live group %s (selector %d) looked up as %d",
                      op, gnames[i], sel_of[i], found);
      else
        HEGEL_ASSERT (found < 0, "after op %d: removed group %s still found at %d", op,
                      gnames[i], found);
    }
  }

  pinctrl_unregister (c->pctldev);
  pc_device_release (&c->dev);
  HEGEL_ASSERT (pc_w.live == 0, "%ld allocations alive after unregister + release", pc_w.live);
  HEGEL_ASSERT (pc_w.devm_bad_free == 0, "devm_kfree of foreign memory");
}

int main (void)
{
  hegel_run_test_n (test_groups, 1000);
  return 0;
}
