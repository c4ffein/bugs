/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** devlink "rate set <vport leaf> tc-bw ..." on mlx5:
** mlx5_esw_devlink_rate_leaf_tc_bw_set (drivers/net/ethernet/mellanox/mlx5/
** core/esw/qos.c) on a vport without QoS, every scheduling cap on.
**
** devlink hands the driver eight u32 values (any value is accepted by the
** netlink policy).  Properties:
**   - a non-zero value on a traffic class the device does not have:
**     -EOPNOTSUPP and nothing created;
**   - all zero: success, no QoS state left behind;
**   - otherwise success, no WARN, the scheduling tree is consistent with the
**     firmware (shim/qos_world.h), and each traffic class's vports-TC TSAR
**     gets the share the code means to give it,
**       min(fw_max, max(1, ceil(tc_bw[tc] * fw_max / sum(tc_bw)))),
**     in exact arithmetic; in particular a larger tc_bw never gets a
**     smaller share.
**
** Reading the code: esw_qos_set_tc_arbiter_bw_shares computes
** tc_bw[tc] * fw_max_bw_share in u32 and esw_qos_calculate_tc_bw_divider
** sums in u32, so large values (hundreds of millions) wrap and the shares
** come out out of proportion (or the sum wraps to 0 and WARNs).
** Expected red for large tc_bw, green for the usual percentages.
*/
#include "eswitch.h"
#include "drivers/net/ethernet/mellanox/mlx5/core/esw/qos.c"
#include "qos_world.h"

static void test_leaf_tc_bw (hegel_testcase *tc)
{
  struct mlx5_shim_caps caps;
  struct netlink_ext_ack ext = { 0 };
  struct mlx5_vport *v;
  struct mlx5_esw_sched_node *vn, *tsar;
  u32 tc_bw[DEVLINK_RATE_TCS_MAX] = { 0 };
  u32 fw_max = HEGEL_DRAW_INT (0, 1) ? 100 : (u32) HEGEL_DRAW_INT (1, 100000);
  u8 max_tc = (u8) HEGEL_DRAW_INT (0, 7);
  int big = HEGEL_DRAW_INT (0, 2) == 0, i, ntcs, err, unsupported = 0, any = 0;
  u64 sum = 0, ref, q;
  char note[256];
  size_t off;

  world_caps_full (&caps, fw_max, max_tc, 3);
  world_init (&caps, 1);
  v = &W_esw.vports[0];
  ntcs = world_num_tcs ();
  off = (size_t) snprintf (note, sizeof note, "fw_max=%u num_tcs=%d tc_bw:", fw_max, ntcs);
  for (i = 0; i < DEVLINK_RATE_TCS_MAX; i++) {
    if (i < ntcs)
      tc_bw[i] = big ? (u32) hegel_draw_u64 (tc, 0, UINT32_MAX) : (u32) HEGEL_DRAW_INT (0, 100);
    else
      tc_bw[i] = HEGEL_DRAW_INT (0, 9) == 0 ? (u32) HEGEL_DRAW_INT (1, 100) : 0;
    unsupported |= i >= ntcs && tc_bw[i];
    any |= tc_bw[i] != 0;
    sum += tc_bw[i];
    off += (size_t) snprintf (note + off, sizeof note - off, " %u", tc_bw[i]);
  }
  hegel_note (tc, note);

  err = mlx5_esw_devlink_rate_leaf_tc_bw_set (&W_rate, v, tc_bw, &ext);

  if (unsupported) {
    HEGEL_ASSERT (err == -EOPNOTSUPP, "tc_bw on a missing traffic class: err %d", err);
    HEGEL_ASSERT (!v->qos.sched_node && mlx5_fw_live == 0, "QoS state left after rejection");
    return;
  }
  HEGEL_ASSERT (err == 0, "leaf tc_bw set failed: %d (%s)", err, ext.msg ? ext.msg : "");
  if (!any) {
    HEGEL_ASSERT (!v->qos.sched_node && mlx5_fw_live == 0, "all-zero tc_bw left QoS state");
    return;
  }
  HEGEL_ASSERT (world_check (0), "after leaf tc_bw set: %s", world_why);
  vn = v->qos.sched_node;
  HEGEL_ASSERT (vn && vn->type == SCHED_NODE_TYPE_TC_ARBITER_TSAR, "vport not a TC arbiter");
  list_for_each_entry (tsar, &vn->children, entry) {
    HEGEL_ASSERT (tsar->tc < ntcs, "vports TC TSAR for tc %u", tsar->tc);
    q = (sum == 0) ? 0 : ((u64) tc_bw[tsar->tc] * fw_max + sum - 1) / sum;
    if (q < 1)
      q = 1;
    ref = q < fw_max ? q : fw_max;
    HEGEL_ASSERT (mlx5_fw[tsar->ix].bw_share == ref,
                  "tc %u: tc_bw %u of %llu, fw_max %u: share %u, exact %llu", tsar->tc,
                  tc_bw[tsar->tc], (unsigned long long) sum, fw_max, mlx5_fw[tsar->ix].bw_share,
                  (unsigned long long) ref);
    HEGEL_ASSERT (vn->tc_bw[tsar->tc] == tc_bw[tsar->tc], "tc_bw not recorded for tc %u",
                  tsar->tc);
  }
}

int main (void)
{
  hegel_run_test_n (test_leaf_tc_bw, 1000);
  return 0;
}
