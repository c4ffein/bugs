/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* pinctrl-utils against a model, with allocation failures:
**   reserve_map (k): afterwards reserved >= num + k, the first num entries
**     are unchanged, every entry past num is zeroed; on -ENOMEM nothing
**     changes;
**   add_map_mux / add_map_configs: with room, append exactly one entry (the
**     configs are a private copy), else -ENOSPC (and a WARN: the caller
**     forgot to reserve) with nothing changed; -ENOMEM leaves the table
**     unchanged;
**   add_config: appends one config to a growing array; on -ENOMEM the old
**     array is still valid and unchanged;
**   free_map frees the table and every configs copy: nothing stays
**     allocated.  num <= reserved always. */
#include "pc_dt_harness.h"

#define MAXM 64

struct mentry { int type; const char *grp; const char *fn; int ncfg; unsigned long cfg[4]; };

static const char * const grp[] = { "g0", "g1", "g2" };
static const char * const fns[] = { "f0", "f1" };

static void test_utils (hegel_testcase *tc)
{
  struct pc_dt_ctl ctl;
  struct pinctrl_map *map = NULL;
  unsigned int reserved = 0, num = 0;
  unsigned long *cfgs = NULL;
  unsigned int ncfgs = 0;
  struct mentry model[MAXM];
  unsigned long cfg_model[64];
  int nmodel = 0, nops, op, expected_warns = 0;
  char buf[160];

  pc_world_reset ();
  pc_dt_ctl_init (&ctl, NULL);
  pc_w.fail_at = hegel_draw_int (tc, 0, 30);

  nops = hegel_draw_int (tc, 1, 40);
  for (op = 0; op < nops; op++) {
    int kind = hegel_draw_int (tc, 0, 3), ret, i;
    unsigned int old_res = reserved, old_num = num;
    int failed_before = pc_w.failed_alloc;

    if (kind == 0) {
      unsigned int k = (unsigned int) hegel_draw_int (tc, 0, 6);
      if (num + k > MAXM)
        k = 0;
      ret = pinctrl_utils_reserve_map (&ctl.pctldev, &map, &reserved, &num, k);
      snprintf (buf, sizeof buf, "op %d: reserve %u (num %u, reserved %u) -> %d", op, k,
                old_num, old_res, ret);
      hegel_note (tc, buf);
      if (ret == 0) {
        HEGEL_ASSERT (reserved >= num + k, "reserve %u: reserved %u < num %u + %u", k,
                      reserved, num, k);
        for (i = (int) num; i < (int) reserved; i++)
          HEGEL_ASSERT (map[i].type == 0 && map[i].data.configs.configs == NULL
                        && map[i].data.configs.group_or_pin == NULL,
                        "entry %d past num %u not zeroed", i, num);
      } else {
        HEGEL_ASSERT (ret == -ENOMEM && pc_w.failed_alloc != failed_before,
                      "reserve returned %d", ret);
        HEGEL_ASSERT (reserved == old_res, "failed reserve changed reserved %u -> %u", old_res,
                      reserved);
      }
    } else if (kind == 1 || kind == 2) {
      const char *g = grp[hegel_draw_int (tc, 0, 2)];
      bool room = num < reserved;
      if (kind == 1) {
        const char *f = fns[hegel_draw_int (tc, 0, 1)];
        ret = pinctrl_utils_add_map_mux (&ctl.pctldev, &map, &reserved, &num, g, f);
        if (ret == 0) {
          model[nmodel].type = PIN_MAP_TYPE_MUX_GROUP;
          model[nmodel].grp = g;
          model[nmodel].fn = f;
          model[nmodel].ncfg = 0;
          nmodel++;
        }
      } else {
        unsigned long c[4];
        int nc = hegel_draw_int (tc, 1, 4), t = hegel_draw_bool (tc)
                 ? PIN_MAP_TYPE_CONFIGS_PIN : PIN_MAP_TYPE_CONFIGS_GROUP;
        for (i = 0; i < nc; i++)
          c[i] = (unsigned long) hegel_draw_u64 (tc, 0, UINT32_MAX);
        ret = pinctrl_utils_add_map_configs (&ctl.pctldev, &map, &reserved, &num, g, c,
                                             (unsigned int) nc, (enum pinctrl_map_type) t);
        if (ret == 0) {
          model[nmodel].type = t;
          model[nmodel].grp = g;
          model[nmodel].ncfg = nc;
          memcpy (model[nmodel].cfg, c, sizeof c);
          nmodel++;
          for (i = 0; i < nc; i++)
            c[i] = ~c[i];         /* the table must hold its own copy */
        }
      }
      snprintf (buf, sizeof buf, "op %d: add %s %s (num %u, reserved %u) -> %d", op,
                kind == 1 ? "mux" : "configs", g, old_num, old_res, ret);
      hegel_note (tc, buf);
      if (!room) {
        HEGEL_ASSERT (ret == -ENOSPC, "add without room returned %d", ret);
        expected_warns++;
      } else if (ret != 0) {
        HEGEL_ASSERT (ret == -ENOMEM && kind == 2, "add returned %d", ret);
      }
      if (ret != 0)
        HEGEL_ASSERT (num == old_num, "failed add changed num %u -> %u", old_num, num);
    } else {
      unsigned long c = (unsigned long) hegel_draw_u64 (tc, 0, UINT32_MAX);
      unsigned int old = ncfgs;
      ret = pinctrl_utils_add_config (&ctl.pctldev, &cfgs, &ncfgs, c);
      if (ret == 0) {
        HEGEL_ASSERT (ncfgs == old + 1 && ncfgs <= 64, "add_config: %u -> %u", old, ncfgs);
        cfg_model[old] = c;
      } else {
        HEGEL_ASSERT (ret == -ENOMEM && ncfgs == old, "add_config failed with %d, n %u", ret, ncfgs);
      }
      for (i = 0; i < (int) ncfgs; i++)
        HEGEL_ASSERT (cfgs[i] == cfg_model[i], "configs[%d] = %#lx, expected %#lx", i, cfgs[i],
                      cfg_model[i]);
      if (ncfgs >= 60)
        break;
    }

    HEGEL_ASSERT (num <= reserved, "num %u > reserved %u", num, reserved);
    HEGEL_ASSERT ((int) num == nmodel, "num %u, model %d", num, nmodel);
    for (i = 0; i < nmodel; i++) {
      HEGEL_ASSERT ((int) map[i].type == model[i].type, "entry %d type %d, model %d", i,
                    (int) map[i].type, model[i].type);
      if (model[i].type == PIN_MAP_TYPE_MUX_GROUP) {
        HEGEL_ASSERT (map[i].data.mux.group == model[i].grp && map[i].data.mux.function == model[i].fn,
                      "entry %d mux changed", i);
      } else {
        int c;
        HEGEL_ASSERT (map[i].data.configs.group_or_pin == model[i].grp
                      && (int) map[i].data.configs.num_configs == model[i].ncfg,
                      "entry %d configs header changed", i);
        for (c = 0; c < model[i].ncfg; c++)
          HEGEL_ASSERT (map[i].data.configs.configs[c] == model[i].cfg[c],
                        "entry %d config %d = %#lx, expected %#lx", i, c,
                        map[i].data.configs.configs[c], model[i].cfg[c]);
      }
    }
  }

  HEGEL_ASSERT (pc_w.warns == expected_warns, "%d WARNs, %d expected (adds without room); first: %s",
                pc_w.warns, expected_warns, pc_w.warn_site ? pc_w.warn_site : "-");
  pinctrl_utils_free_map (&ctl.pctldev, map, num);
  kfree (cfgs);
  HEGEL_ASSERT (pc_w.live == 0, "%ld allocations leaked", pc_w.live);
}

int main (void)
{
  hegel_run_test_n (test_utils, 1500);
  return 0;
}
