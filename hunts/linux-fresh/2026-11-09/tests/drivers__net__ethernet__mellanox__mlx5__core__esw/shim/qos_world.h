/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Included after drivers/net/ethernet/mellanox/mlx5/core/esw/qos.c: one
** device + E-Switch + vports (no shared devlink, so QoS serializes on
** esw->state_lock), cap presets, and an invariant checker over the driver's
** scheduling tree and the fake firmware (shim/eswitch.h).
*/
#ifndef MLX5_QOS_WORLD_H
#define MLX5_QOS_WORLD_H

static struct mlx5_core_dev W_dev;
static struct mlx5_eswitch W_esw;
static struct devlink W_devlink;
static struct devlink_rate W_rate;     /* the devlink_rate argument; mlx5 only reads ->devlink */

/* Every scheduling feature on; fw_max = max_tsar_bw_share. */
static void world_caps_full (struct mlx5_shim_caps *c, u32 fw_max, u8 max_tc, u32 log_depth)
{
  memset (c, 0, sizeof *c);
  c->qos = 1;
  c->vhca_id = 7;
  c->esw_scheduling = 1;
  c->esw_bw_share = 1;
  c->max_tsar_bw_share = fw_max;
  c->log_esw_max_sched_depth = log_depth;
  c->max_tc = max_tc;
  c->link_speed_max = 400000;            /* Mbps */
  c->elem_tsar = c->elem_vport = c->elem_vport_tc = c->elem_rate_limit = true;
  c->tsar_dwrr = c->tsar_tc_arb = true;
}

static void world_init (const struct mlx5_shim_caps *caps, int nvports)
{
  int i;

  memset (&W_dev, 0, sizeof W_dev);
  memset (&W_esw, 0, sizeof W_esw);
  W_dev.caps = *caps;
  W_dev.priv.eswitch = &W_esw;
  W_esw.dev = &W_dev;
  W_esw.mode = MLX5_ESWITCH_OFFLOADS;
  W_esw.nvports = nvports;
  for (i = 0; i < nvports; i++) {
    W_esw.vports[i].dev = &W_dev;
    W_esw.vports[i].vport = (u16) (i + 1);
  }
  W_devlink.esw = &W_esw;
  W_rate.devlink = &W_devlink;
}

static int world_num_tcs (void)
{
  int n = W_dev.caps.max_tc + 1;
  return n < DEVLINK_RATE_TCS_MAX ? n : DEVLINK_RATE_TCS_MAX;
}

/* ---- invariants ---- */
static char world_why[256];
static int world_nodes_seen;

#define WORLD_REQUIRE(cond, ...)                                       \
  do {                                                                 \
    if (!(cond)) {                                                     \
      snprintf (world_why, sizeof world_why, __VA_ARGS__);             \
      return 0;                                                        \
    }                                                                  \
  } while (0)

static int world_check_node (const struct mlx5_esw_sched_node *n, int depth)
{
  const struct mlx5_esw_sched_node *c;
  const struct mlx5_fw_elem *e;

  WORLD_REQUIRE (depth < 64, "tree deeper than 64 (cycle?)");
  world_nodes_seen++;
  WORLD_REQUIRE (mlx5_fw_is_live (n->ix), "node type %d has ix %u, not a live element",
                 n->type, n->ix);
  e = &mlx5_fw[n->ix];
  if (n->type != SCHED_NODE_TYPE_ROOT) {
    WORLD_REQUIRE (e->bw_share == n->bw_share, "node %u type %d: fw bw_share %u, driver %u",
                   n->ix, n->type, e->bw_share, n->bw_share);
    WORLD_REQUIRE (e->max_average_bw == n->max_rate, "node %u type %d: fw max %u, driver %u",
                   n->ix, n->type, e->max_average_bw, n->max_rate);
  }
  switch (n->type) {
  case SCHED_NODE_TYPE_VPORT:
    WORLD_REQUIRE (e->type == SCHEDULING_CONTEXT_ELEMENT_TYPE_VPORT && n->vport
                   && e->vport == n->vport->vport, "vport node %u: fw type %u vport %u",
                   n->ix, e->type, e->vport);
    WORLD_REQUIRE (list_empty (&n->children), "vport node %u has children", n->ix);
    break;
  case SCHED_NODE_TYPE_VPORT_TC:
    WORLD_REQUIRE (e->type == SCHEDULING_CONTEXT_ELEMENT_TYPE_VPORT_TC && e->tc == n->tc,
                   "vport TC node %u: fw type %u tc %u, driver tc %u", n->ix, e->type, e->tc,
                   n->tc);
    break;
  case SCHED_NODE_TYPE_TC_ARBITER_TSAR:
    WORLD_REQUIRE (e->type == SCHEDULING_CONTEXT_ELEMENT_TYPE_TSAR
                   && e->tsar_type == TSAR_ELEMENT_TSAR_TYPE_TC_ARB,
                   "TC arbiter %u: fw type %u tsar %u", n->ix, e->type, e->tsar_type);
    break;
  case SCHED_NODE_TYPE_ROOT:
  case SCHED_NODE_TYPE_VPORTS_TSAR:
  case SCHED_NODE_TYPE_VPORTS_TC_TSAR:
    WORLD_REQUIRE (e->type == SCHEDULING_CONTEXT_ELEMENT_TYPE_TSAR
                   && e->tsar_type == TSAR_ELEMENT_TSAR_TYPE_DWRR,
                   "TSAR node %u type %d: fw type %u tsar %u", n->ix, n->type, e->type,
                   e->tsar_type);
    break;
  default:
    WORLD_REQUIRE (0, "node %u of type %d inside the tree", n->ix, n->type);
  }
  list_for_each_entry (c, &n->children, entry) {
    WORLD_REQUIRE (c->parent == n, "child %u of %u has parent pointer to another node", c->ix,
                   n->ix);
    WORLD_REQUIRE (c->level == n->level + 1, "child %u level %u, parent %u level %u", c->ix,
                   c->level, n->ix, n->level);
    WORLD_REQUIRE (mlx5_fw_is_live (c->ix) && mlx5_fw[c->ix].parent == n->ix,
                   "child %u (type %d) is under fw element %u, driver parent %u", c->ix,
                   c->type, mlx5_fw_is_live (c->ix) ? mlx5_fw[c->ix].parent : 0, n->ix);
    if (!world_check_node (c, depth + 1))
      return 0;
  }
  return 1;
}

/* Returns 1 if every invariant holds, else 0 with world_why set.
** n_user_nodes: rate nodes created through mlx5_esw_devlink_rate_node_new
** and not deleted. */
static int world_check (int n_user_nodes)
{
  int i, t, vports_with_qos = 0, rate_limiters = 0, expect_refs;

  WORLD_REQUIRE (mlx5_shim_locks_held == 0, "%d locks held between operations",
                 mlx5_shim_locks_held);
  WORLD_REQUIRE (mlx5_shim_warns == 0, "WARN_ON at %s", mlx5_shim_warn_where);
  WORLD_REQUIRE (mlx5_fw_violations == 0, "firmware misuse: %s", mlx5_fw_violation_msg);

  for (i = 0; i < W_esw.nvports; i++) {
    const struct mlx5_vport *v = &W_esw.vports[i];
    const struct mlx5_esw_sched_node *n = v->qos.sched_node;
    if (!n) {
      WORLD_REQUIRE (!v->qos.sched_nodes, "vport %d: TC nodes without a vport node", i);
      continue;
    }
    vports_with_qos++;
    WORLD_REQUIRE (n->vport == v, "vport %d: its node points to another vport", i);
    if (n->type == SCHED_NODE_TYPE_RATE_LIMITER) {
      rate_limiters++;
      WORLD_REQUIRE (mlx5_fw_is_live (n->ix)
                     && mlx5_fw[n->ix].type == SCHEDULING_CONTEXT_ELEMENT_TYPE_RATE_LIMIT,
                     "vport %d: rate limiter element %u not live", i, n->ix);
      WORLD_REQUIRE (n->parent && n->parent->type == SCHED_NODE_TYPE_TC_ARBITER_TSAR,
                     "vport %d: rate limiter whose parent is not a TC arbiter", i);
      WORLD_REQUIRE (mlx5_fw[n->ix].max_average_bw == n->max_rate,
                     "vport %d: rate limiter fw max %u, driver %u", i,
                     mlx5_fw[n->ix].max_average_bw, n->max_rate);
    }
    if (n->type == SCHED_NODE_TYPE_RATE_LIMITER || n->type == SCHED_NODE_TYPE_TC_ARBITER_TSAR) {
      WORLD_REQUIRE (v->qos.sched_nodes, "vport %d: TC QoS without TC nodes", i);
      for (t = 0; t < world_num_tcs (); t++) {
        const struct mlx5_esw_sched_node *tn = v->qos.sched_nodes[t];
        WORLD_REQUIRE (tn && tn->type == SCHED_NODE_TYPE_VPORT_TC && tn->vport == v
                       && tn->tc == t, "vport %d: TC node %d missing or wrong", i, t);
        if (n->type == SCHED_NODE_TYPE_RATE_LIMITER)
          WORLD_REQUIRE (mlx5_fw_is_live (tn->ix) && mlx5_fw[tn->ix].max_bw_obj_id == n->ix,
                         "vport %d: TC node %d not bound to its rate limiter", i, t);
      }
    } else {
      WORLD_REQUIRE (!v->qos.sched_nodes, "vport %d: TC nodes on a type-%d vport", i, n->type);
    }
  }

  expect_refs = vports_with_qos + n_user_nodes;
  WORLD_REQUIRE (W_esw.qos.refcnt.refs == expect_refs, "qos refcount %d, users %d",
                 W_esw.qos.refcnt.refs, expect_refs);
  if (!expect_refs) {
    WORLD_REQUIRE (!W_esw.qos.root, "root kept without users");
    WORLD_REQUIRE (mlx5_fw_live == 0, "%d firmware elements live without any QoS user",
                   mlx5_fw_live);
    return 1;
  }
  WORLD_REQUIRE (W_esw.qos.root != NULL, "QoS users but no root");
  WORLD_REQUIRE (W_esw.qos.root->level == 1, "root level %u", W_esw.qos.root->level);
  world_nodes_seen = 0;
  if (!world_check_node (W_esw.qos.root, 0))
    return 0;
  WORLD_REQUIRE (world_nodes_seen + rate_limiters == mlx5_fw_live,
                 "%d driver elements, %d live firmware elements (leak or stray)",
                 world_nodes_seen + rate_limiters, mlx5_fw_live);
  return 1;
}

/* bw_share sanity among the children of every node whose shares come from
** min_rate (not the vports TC TSARs, whose shares come from tc_bw):
** min_a <= min_b implies bw_a <= bw_b. */
static int world_check_shares_node (const struct mlx5_esw_sched_node *n)
{
  const struct mlx5_esw_sched_node *a, *b;

  list_for_each_entry (a, &n->children, entry) {
    if (a->type != SCHED_NODE_TYPE_VPORTS_TC_TSAR)
      list_for_each_entry (b, &n->children, entry)
        if (b->type != SCHED_NODE_TYPE_VPORTS_TC_TSAR && a->min_rate <= b->min_rate)
          WORLD_REQUIRE (a->bw_share <= b->bw_share,
                         "siblings under %u: min %u -> share %u but min %u -> share %u", n->ix,
                         a->min_rate, a->bw_share, b->min_rate, b->bw_share);
    if (!world_check_shares_node (a))
      return 0;
  }
  return 1;
}

static int world_check_shares (void)
{
  return !W_esw.qos.root || world_check_shares_node (W_esw.qos.root);
}

#endif /* MLX5_QOS_WORLD_H */
