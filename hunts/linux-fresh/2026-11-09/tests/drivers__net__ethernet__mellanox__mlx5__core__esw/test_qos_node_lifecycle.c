/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** devlink rate NODES on mlx5 (drivers/net/ethernet/mellanox/mlx5/core/esw/
** qos.c): a random sequence of
**   new    mlx5_esw_devlink_rate_node_new  (create a vports TSAR under root)
**   del    mlx5_esw_devlink_rate_node_del  (destroy it)
**   share  mlx5_esw_devlink_rate_node_tx_share_set (min rate, Mbps)
**   max    mlx5_esw_devlink_rate_node_tx_max_set   (max rate, Mbps)
** on up to 6 nodes, every scheduling cap on, no shared devlink.
**
** Model: the set of live nodes and each node's (max_rate, min_rate).
** Properties after every step:
**   - new succeeds and yields a distinct node directly under the root; del
**     succeeds; share/max succeed and the firmware element holds the value
**     that was set;
**   - the scheduling tree agrees with the firmware (shim/qos_world.h) with
**     the live-node count as the expected reference count;
**   - share granularity: a node with a strictly larger min_rate never gets a
**     strictly smaller bw_share than a sibling (share ordering);
**   - no WARN, no firmware misuse, lock released;
** and after deleting every node: no firmware element, root, allocation or
** reference remains.
*/
#include "eswitch.h"
#include "drivers/net/ethernet/mellanox/mlx5/core/esw/qos.c"
#include "qos_world.h"

#define MAXNODES 6

static void test_node_lifecycle (hegel_testcase *tc)
{
  struct mlx5_shim_caps caps;
  struct netlink_ext_ack ext = { 0 };
  struct mlx5_esw_sched_node *nodes[MAXNODES] = { 0 };
  u32 min_rate[MAXNODES] = { 0 }, max_rate[MAXNODES] = { 0 };
  u32 fw_max = HEGEL_DRAW_INT (0, 1) ? 100 : (u32) HEGEL_DRAW_INT (1, 10000);
  int nsteps = HEGEL_DRAW_INT (1, 40), step, i, j, err, nlive;
  void *priv;
  char note[160];

  world_caps_full (&caps, fw_max, 0, 4);
  world_init (&caps, 0);     /* nodes only, no vports */

  for (step = 0; step < nsteps; step++) {
    int op = HEGEL_DRAW_INT (0, 3), slot = HEGEL_DRAW_INT (0, MAXNODES - 1);
    u32 mbps = (u32) HEGEL_DRAW_INT (0, 1) ? 0 : (u32) HEGEL_DRAW_INT (1, 400000);

    switch (op) {
    case 0: /* new */
      if (nodes[slot])
        continue;
      priv = NULL;
      err = mlx5_esw_devlink_rate_node_new (&W_rate, &priv, &ext);
      HEGEL_ASSERT (err == 0 && priv, "node_new failed: %d (%s)", err, ext.msg ? ext.msg : "");
      nodes[slot] = priv;
      min_rate[slot] = max_rate[slot] = 0;
      HEGEL_ASSERT (nodes[slot]->type == SCHED_NODE_TYPE_VPORTS_TSAR
                    && nodes[slot]->parent == W_esw.qos.root, "new node not a child of root");
      for (i = 0; i < MAXNODES; i++)
        if (i != slot && nodes[i])
          HEGEL_ASSERT (nodes[i] != nodes[slot], "node_new reused a live node");
      break;
    case 1: /* del */
      if (!nodes[slot])
        continue;
      err = mlx5_esw_devlink_rate_node_del (&W_rate, nodes[slot], &ext);
      HEGEL_ASSERT (err == 0, "node_del failed: %d", err);
      nodes[slot] = NULL;
      break;
    case 2: /* tx_share (min) */
      if (!nodes[slot])
        continue;
      err = mlx5_esw_devlink_rate_node_tx_share_set (&W_rate, nodes[slot],
                                                     (u64) mbps * 125000, &ext);
      HEGEL_ASSERT (err == 0, "tx_share failed: %d (%s)", err, ext.msg ? ext.msg : "");
      min_rate[slot] = mbps;
      HEGEL_ASSERT (nodes[slot]->min_rate == mbps, "min_rate %u, set %u", nodes[slot]->min_rate,
                    mbps);
      break;
    default: /* tx_max */
      if (!nodes[slot])
        continue;
      err = mlx5_esw_devlink_rate_node_tx_max_set (&W_rate, nodes[slot],
                                                   (u64) mbps * 125000, &ext);
      HEGEL_ASSERT (err == 0, "tx_max failed: %d (%s)", err, ext.msg ? ext.msg : "");
      max_rate[slot] = mbps;
      HEGEL_ASSERT (nodes[slot]->max_rate == mbps && mlx5_fw[nodes[slot]->ix].max_average_bw == mbps,
                    "max_rate driver %u fw %u, set %u", nodes[slot]->max_rate,
                    mlx5_fw[nodes[slot]->ix].max_average_bw, mbps);
      break;
    }
    snprintf (note, sizeof note, "step %d: op %d slot %d mbps %u", step, op, slot, mbps);
    hegel_note (tc, note);

    nlive = 0;
    for (i = 0; i < MAXNODES; i++)
      nlive += nodes[i] != NULL;
    HEGEL_ASSERT (world_check (nlive), "step %d: %s", step, world_why);
    HEGEL_ASSERT (world_check_shares (), "step %d: %s", step, world_why);
    for (i = 0; i < MAXNODES; i++)
      for (j = 0; j < MAXNODES; j++)
        if (nodes[i] && nodes[j] && min_rate[i] > min_rate[j])
          HEGEL_ASSERT (nodes[i]->bw_share >= nodes[j]->bw_share,
                        "min %u -> share %u, but min %u -> share %u", min_rate[i],
                        nodes[i]->bw_share, min_rate[j], nodes[j]->bw_share);
  }

  for (i = 0; i < MAXNODES; i++)
    if (nodes[i])
      HEGEL_ASSERT (mlx5_esw_devlink_rate_node_del (&W_rate, nodes[i], &ext) == 0, "final del");
  HEGEL_ASSERT (world_check (0), "after deleting every node: %s", world_why);
  HEGEL_ASSERT (mlx5_fw_live == 0 && !W_esw.qos.root && W_esw.qos.refcnt.refs == 0,
                "left: %d fw, root %p, refs %d", mlx5_fw_live, (void *) W_esw.qos.root,
                W_esw.qos.refcnt.refs);
  HEGEL_ASSERT (mlx5_shim_live_allocs == 0, "%ld allocations leaked", mlx5_shim_live_allocs);
}

int main (void)
{
  hegel_run_test_n (test_node_lifecycle, 800);
  return 0;
}
