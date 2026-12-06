/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Per-vport FDB table cache (drivers/net/ethernet/mellanox/mlx5/core/esw/
** vporttbl.c): mlx5_esw_vporttbl_get / _put against a refcount model keyed
** by (chain, prio, vport, namespace).
**
** Random get/put sequences over a small key space (two namespaces, so equal
** numbers under different namespaces must stay distinct), with injected
** namespace-lookup / table-create / allocation failures, and optionally a
** degenerate hash (every key in one bucket, so only the key compare tells
** entries apart).  Properties after every step:
**   - get on a live key returns the same table and adds a reference;
**   - get on a new key returns a new table, or an ERR_PTR on an injected
**     failure, leaving nothing behind;
**   - distinct live keys never share a table;
**   - put drops one reference; the last one destroys the table exactly once;
**     put on a key that is not live changes nothing;
**   - live flow tables == live keys in the model; lock released;
** and after putting every reference: no table and no allocation left.
*/
#include "eswitch.h"
#include "drivers/net/ethernet/mellanox/mlx5/core/esw/vporttbl.c"

#define NKEYS 24

static struct mlx5_core_dev V_dev;
static struct mlx5_eswitch V_esw;
static struct esw_vport_tbl_namespace V_ns[2];

struct model_key { u32 chain; u16 prio, vport; int ns; int refs; struct mlx5_flow_table *ft; };
static struct model_key keys[NKEYS];

static void key_attr (const struct model_key *k, struct mlx5_vport_tbl_attr *a)
{
  memset (a, 0, sizeof *a);
  a->chain = k->chain;
  a->prio = k->prio;
  a->vport = k->vport;
  a->vport_ns = &V_ns[k->ns];
}

static void test_vporttbl_model (hegel_testcase *tc)
{
  struct mlx5_vport_tbl_attr a;
  struct mlx5_flow_table *ft;
  int nsteps, step, i, j, live, refs;
  char note[160];

  memset (&V_dev, 0, sizeof V_dev);
  memset (&V_esw, 0, sizeof V_esw);
  V_dev.caps.vhca_id = (u32) HEGEL_DRAW_INT (0, 0xffff);
  V_esw.dev = &V_dev;
  V_esw.offloads.encap = HEGEL_DRAW_BOOL ();
  V_esw.params.large_group_num = HEGEL_DRAW_INT (1, 64);
  mlx5_shim_hash_degenerate = HEGEL_DRAW_BOOL ();
  for (i = 0; i < 2; i++) {
    V_ns[i].max_fte = HEGEL_DRAW_INT (1, 1 << 16);
    V_ns[i].max_num_groups = HEGEL_DRAW_INT (0, 1) ? 0 : HEGEL_DRAW_INT (1, 32);
    V_ns[i].flags = 0;
  }
  /* Key space: small, with deliberate near-duplicates. */
  for (i = 0; i < NKEYS; i++) {
    keys[i].chain = (u32) HEGEL_DRAW_INT (0, 2);
    keys[i].prio = (u16) HEGEL_DRAW_INT (0, 2);
    keys[i].vport = (u16) HEGEL_DRAW_INT (0, 2);
    keys[i].ns = HEGEL_DRAW_INT (0, 1);
    keys[i].refs = 0;
    keys[i].ft = NULL;
  }
  /* Identical drawn keys are one model key: point duplicates at the first. */

  nsteps = HEGEL_DRAW_INT (1, 80);
  for (step = 0; step < nsteps; step++) {
    int k = HEGEL_DRAW_INT (0, NKEYS - 1), canon = k, is_get = HEGEL_DRAW_INT (0, 2) != 0;
    int fail = HEGEL_DRAW_INT (0, 9) == 0 ? HEGEL_DRAW_INT (1, 3) : 0;

    for (j = 0; j < k; j++)
      if (keys[j].chain == keys[k].chain && keys[j].prio == keys[k].prio
          && keys[j].vport == keys[k].vport && keys[j].ns == keys[k].ns) {
        canon = j;
        break;
      }
    snprintf (note, sizeof note, "step %d: %s key %d (chain %u prio %u vport %u ns %d) fail=%d",
              step, is_get ? "get" : "put", canon, keys[canon].chain, keys[canon].prio,
              keys[canon].vport, keys[canon].ns, fail);
    hegel_note (tc, note);
    key_attr (&keys[canon], &a);

    if (is_get) {
      mlx5_shim_no_fdb_ns = fail == 1;
      mlx5_shim_fw_fail_at = fail == 2 ? 1 : 0;
      mlx5_shim_alloc_fail_at = fail == 3 ? 1 : 0;
      ft = mlx5_esw_vporttbl_get (&V_esw, &a);
      mlx5_shim_no_fdb_ns = 0;
      mlx5_shim_fw_fail_at = 0;
      mlx5_shim_alloc_fail_at = 0;
      if (keys[canon].refs) {
        HEGEL_ASSERT (ft == keys[canon].ft, "get on a live key returned another table");
        keys[canon].refs++;
      } else if (fail) {
        HEGEL_ASSERT (IS_ERR (ft), "get with injected failure %d did not fail", fail);
      } else {
        HEGEL_ASSERT (ft && !IS_ERR (ft), "get on a new key failed: %ld", PTR_ERR (ft));
        for (i = 0; i < NKEYS; i++)
          HEGEL_ASSERT (!keys[i].refs || keys[i].ft != ft, "two live keys share a table");
        keys[canon].ft = ft;
        keys[canon].refs = 1;
      }
    } else {
      mlx5_esw_vporttbl_put (&V_esw, &a);
      if (keys[canon].refs && --keys[canon].refs == 0)
        keys[canon].ft = NULL;
    }

    HEGEL_ASSERT (mlx5_shim_locks_held == 0, "lock held after step %d", step);
    live = 0;
    for (i = 0; i < NKEYS; i++)
      live += keys[i].refs > 0;
    HEGEL_ASSERT (mlx5_shim_live_tables == live, "step %d: %ld live tables, model %d", step,
                  mlx5_shim_live_tables, live);
    for (i = 0; i < NKEYS; i++)
      if (keys[i].refs)
        HEGEL_ASSERT (keys[i].ft->live, "key %d's table is not live", i);
  }

  for (i = 0; i < NKEYS; i++)
    for (refs = keys[i].refs; refs > 0; refs--) {
      key_attr (&keys[i], &a);
      mlx5_esw_vporttbl_put (&V_esw, &a);
    }
  HEGEL_ASSERT (mlx5_shim_live_tables == 0, "%ld tables left", mlx5_shim_live_tables);
  HEGEL_ASSERT (mlx5_shim_live_allocs == 0, "%ld allocations left", mlx5_shim_live_allocs);
}

int main (void)
{
  hegel_run_test_n (test_vporttbl_model, 1000);
  return 0;
}
