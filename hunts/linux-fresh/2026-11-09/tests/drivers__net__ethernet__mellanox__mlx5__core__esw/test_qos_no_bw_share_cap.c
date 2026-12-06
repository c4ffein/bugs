/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** mlx5 E-Switch QoS on a device that can schedule (qos, esw_scheduling) but
** reports no bandwidth-share support (esw_bw_share = 0 and/or
** max_tsar_bw_share = 0).  drivers/net/ethernet/mellanox/mlx5/core/esw/qos.c
** checks those caps in esw_qos_sched_elem_config ("-EOPNOTSUPP when a
** bw_share is asked for and unsupported").
**
** Property: setting a min rate (legacy mlx5_esw_qos_set_vport_rate, or the
** devlink leaf tx_share op) on such a device returns 0 or -EOPNOTSUPP and
** never crashes; the tree stays consistent with the firmware; whatever
** succeeded programs no non-zero bw_share into the firmware.
**
** Reading the code: esw_qos_normalize_min_rate first calls
** esw_qos_calculate_min_rate_divider, which divides the largest min_rate by
** max_tsar_bw_share before any cap check: max_tsar_bw_share == 0 with a
** non-zero min rate is an integer division by zero (UBSan, then SIGFPE).
** Expected red when max_tsar_bw_share is 0.
*/
#include "eswitch.h"
#include "drivers/net/ethernet/mellanox/mlx5/core/esw/qos.c"
#include "qos_world.h"

static void test_no_bw_share_cap (hegel_testcase *tc)
{
  struct mlx5_shim_caps caps;
  struct netlink_ext_ack ext = { 0 };
  struct mlx5_vport *v;
  u32 fw_max = HEGEL_DRAW_INT (0, 2) ? 0 : (u32) HEGEL_DRAW_INT (1, 100);
  int bw_cap = HEGEL_DRAW_BOOL ();
  int via_devlink = HEGEL_DRAW_BOOL ();
  u32 min_mbps = (u32) HEGEL_DRAW_INT (1, 400000);
  int nv = HEGEL_DRAW_INT (1, 3), i, err;
  char note[128];

  hegel_assume (tc, !bw_cap || fw_max == 0 || HEGEL_DRAW_INT (0, 3) == 0);
  world_caps_full (&caps, fw_max, 0, 3);
  caps.esw_bw_share = (u32) bw_cap;
  world_init (&caps, nv);
  snprintf (note, sizeof note, "esw_bw_share=%d max_tsar_bw_share=%u min=%u Mbps via %s", bw_cap,
            fw_max, min_mbps, via_devlink ? "devlink tx_share" : "set_vport_rate");
  hegel_note (tc, note);

  for (i = 0; i < nv; i++) {
    v = &W_esw.vports[i];
    if (via_devlink)
      err = mlx5_esw_devlink_rate_leaf_tx_share_set (&W_rate, v, (u64) min_mbps * 125000, &ext);
    else
      err = mlx5_esw_qos_set_vport_rate (v, 0, min_mbps);
    HEGEL_ASSERT (err == 0 || err == -EOPNOTSUPP, "vport %d: err %d", i, err);
    HEGEL_ASSERT (world_check (0), "vport %d: %s", i, world_why);
  }
  if (!bw_cap || fw_max == 0)
    for (i = 1; i < (int) mlx5_fw_next; i++)
      HEGEL_ASSERT (!mlx5_fw[i].live || mlx5_fw[i].bw_share == 0,
                    "element %d got bw_share %u on a device without bw_share", i,
                    mlx5_fw[i].bw_share);
}

int main (void)
{
  hegel_run_test_n (test_no_bw_share_cap, 300);
  return 0;
}
