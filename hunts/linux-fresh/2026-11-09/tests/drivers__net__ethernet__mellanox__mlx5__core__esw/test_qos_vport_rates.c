/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Per-VF rates on mlx5 (ip link set ... vf N min_tx_rate/max_tx_rate):
** mlx5_esw_qos_set_vport_rate and mlx5_esw_qos_get_vport_rate
** (drivers/net/ethernet/mellanox/mlx5/core/esw/qos.c), then
** mlx5_esw_qos_vport_disable for every vport, as vport cleanup does.
**
** Several vports get drawn (max, min) rates in Mbps, some set more than
** once.  Properties after every call:
**   - it succeeds (every cap on, fw_max >= 1) and get_vport_rate reads back
**     exactly what was set;
**   - the scheduling tree and the firmware agree (shim/qos_world.h);
**   - bw_share follows min_rate: among siblings, a smaller min_rate never
**     gets a larger share, and min rates at least 2x apart get different
**     shares (above the share granularity max_min / fw_max); with every min_rate 0 all shares are 0, otherwise all >= 1
**     and <= fw_max;
** and after disabling every vport: no firmware element, allocation, root
** or reference is left.
*/
#include "eswitch.h"
#include "drivers/net/ethernet/mellanox/mlx5/core/esw/qos.c"
#include "qos_world.h"

static u32 draw_rate (hegel_testcase *tc)
{
  switch (HEGEL_DRAW_INT (0, 3)) {
  case 0: return 0;
  case 1: return (u32) HEGEL_DRAW_INT (1, 300);
  case 2: return (u32) HEGEL_DRAW_INT (1, 400000);
  default: return (u32) HEGEL_DRAW_INT (99, 401) * (u32) HEGEL_DRAW_INT (1, 3);
  }
}

static void test_vport_rates (hegel_testcase *tc)
{
  struct mlx5_shim_caps caps;
  u32 fw_max = HEGEL_DRAW_INT (0, 1) ? 100 : (u32) HEGEL_DRAW_INT (1, 5000);
  int nv = HEGEL_DRAW_INT (1, MLX5_SHIM_MAX_VPORTS), nsteps = HEGEL_DRAW_INT (1, 20);
  int step, i, j, err, any_min;
  u32 maxr, minr, gmax, gmin, max_min, gran;
  char note[128];

  world_caps_full (&caps, fw_max, 0, 3);
  world_init (&caps, nv);

  for (step = 0; step < nsteps; step++) {
    struct mlx5_vport *v = &W_esw.vports[HEGEL_DRAW_INT (0, nv - 1)];
    maxr = draw_rate (tc);
    minr = draw_rate (tc);
    snprintf (note, sizeof note, "step %d: vport %u max %u min %u (fw_max %u)", step, v->vport,
              maxr, minr, fw_max);
    hegel_note (tc, note);
    err = mlx5_esw_qos_set_vport_rate (v, maxr, minr);
    HEGEL_ASSERT (err == 0, "set_vport_rate failed: %d", err);
    HEGEL_ASSERT (mlx5_esw_qos_get_vport_rate (v, &gmax, &gmin) && gmax == maxr && gmin == minr,
                  "get_vport_rate gives (%u, %u)", gmax, gmin);
    HEGEL_ASSERT (world_check (0), "after set_vport_rate: %s", world_why);
    HEGEL_ASSERT (world_check_shares (), "after set_vport_rate: %s", world_why);

    any_min = 0;
    max_min = 0;
    for (i = 0; i < nv; i++)
      if (W_esw.vports[i].qos.sched_node && W_esw.vports[i].qos.sched_node->min_rate) {
        any_min = 1;
        if (W_esw.vports[i].qos.sched_node->min_rate > max_min)
          max_min = W_esw.vports[i].qos.sched_node->min_rate;
      }
    /* Share granularity: one share unit is max_min / fw_max Mbps (at least 1). */
    gran = max_min / fw_max > 1 ? max_min / fw_max : 1;
    for (i = 0; i < nv; i++) {
      const struct mlx5_esw_sched_node *a = W_esw.vports[i].qos.sched_node;
      if (!a)
        continue;
      if (!any_min)
        HEGEL_ASSERT (a->bw_share == 0, "share %u with no min rate anywhere", a->bw_share);
      else
        HEGEL_ASSERT (a->bw_share >= 1 && a->bw_share <= fw_max, "share %u outside [1, %u]",
                      a->bw_share, fw_max);
      for (j = 0; j < nv; j++) {
        const struct mlx5_esw_sched_node *b = W_esw.vports[j].qos.sched_node;
        if (b && a->min_rate >= gran && (u64) b->min_rate >= 2 * (u64) a->min_rate)
          HEGEL_ASSERT (b->bw_share > a->bw_share,
                        "min %u -> share %u, but min %u (>= 2x) -> share %u", a->min_rate,
                        a->bw_share, b->min_rate, b->bw_share);
      }
    }
  }

  mutex_lock (&W_esw.state_lock);
  for (i = 0; i < nv; i++)
    mlx5_esw_qos_vport_disable (&W_esw.vports[i]);
  mutex_unlock (&W_esw.state_lock);
  HEGEL_ASSERT (world_check (0), "after disabling every vport: %s", world_why);
  HEGEL_ASSERT (mlx5_fw_live == 0 && !W_esw.qos.root && W_esw.qos.refcnt.refs == 0,
                "left: %d fw elements, root %p, refs %d", mlx5_fw_live, (void *) W_esw.qos.root,
                W_esw.qos.refcnt.refs);
  HEGEL_ASSERT (mlx5_shim_live_allocs == 0, "%ld allocations leaked", mlx5_shim_live_allocs);
}

int main (void)
{
  hegel_run_test_n (test_vport_rates, 800);
  return 0;
}
