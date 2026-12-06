/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/ceph/osdmap.c  ceph_pg_to_up_acting_osds(), pg_to_raw_osds(),
**            do_crush(), get_workspace() / put_workspace(),
**            remove_nonexistent_osds(), apply_upmap(), raw_to_up_osds(),
**            apply_primary_affinity(), get_temp_osds(), osds_valid();
**            net/ceph/crush/mapper.c crush_do_rule() underneath
** Property:  on a map a monitor can produce, for PGs of every pool:
**            (1) the up and acting sets satisfy osds_valid (the function's
**                own closing WARN_ON) and hold at most CEPH_PG_MAX_SIZE OSDs;
**            (2) the up set of a replicated pool holds only OSDs that exist
**                and are up, primary first; an erasure pool's holds such
**                OSDs or CRUSH_ITEM_NONE, and its primary is one of them;
**            (3) without a pg_upmap[_items] entry the up set comes from
**                CRUSH: no OSD twice, no more than the pool's size;
**            (4) with a pg_upmap entry (no target marked out, no
**                pg_upmap_items, default affinities) the up set is exactly
**                that entry minus the OSDs that are not up;
**            (5) with a pg_temp entry that has an OSD left after the same
**                filter, the acting set is exactly the filtered entry;
**                otherwise acting equals up;
**            (6) the answer does not depend on which PGs were mapped before:
**                a second map decoded from the same bytes and asked in the
**                opposite order gives the same sets (the CRUSH workspace is
**                reused across calls).
** Contract:  osdmap.c:2676 ("By definition of an up set, the result won't
**            contain nonexistent or down OSDs"), :2614 apply_upmap, :2785
**            get_temp_osds, :2863 WARN_ON (!osds_valid (up) || !osds_valid
**            (acting)), :1004 workspace manager; caller
**            net/ceph/osd_client.c:1641 calc_target.
** Inputs:    the model's full map: 0..10 OSDs in any state and weight, a
**            tree of hosts / racks / root with buckets of all five
**            algorithms, rules of one take, one or two choose[leaf]
**            firstn / indep steps and an emit, pools of size 1..6, choose
**            args, primary affinities, pg_temp and upmap entries naming OSDs
**            below max_osd.  Two things are left to their own tests: a tree
**            bucket of zero weight and a size that is not a power of two
**            (test_crush_tree_zero_weight.c), and primary_temp
**            (test_primary_temp_empty_up.c).
** Would catch: a down OSD left in an up set; a pg_upmap applied although a
**            target is out; pg_temp filtering that keeps a hole in a
**            replicated set; a stale permutation in the reused workspace.
** Artifact risk: (3) assumes the generated rules cannot legitimately emit
**            one OSD twice — one take, a hierarchy that is a tree, every
**            device in at most one host.  The rule generator also produces
**            rules no administrator would write (a choose for a type that
**            is not on the path); those map to nothing, which every
**            property allows. */

#include "model.h"

#define MAX_RESULTS 64

struct pg_result {
  struct ceph_pg   raw;
  struct ceph_osds up, acting;
};

static int m_osd_is_up (const struct m_map *m, int osd)
{
  uint32_t both = CEPH_OSD_EXISTS | CEPH_OSD_UP;

  return osd >= 0 && (uint32_t) osd < m->max_osd && (m->state[osd] & both) == both;
}

/* keep the OSDs that are up; a replicated pool closes the gaps, an erasure
** pool leaves CRUSH_ITEM_NONE in them */
static int m_filter_up (const struct m_map *m, const struct m_pool *p, const int32_t *in, int n,
                        int *out)
{
  int i, k = 0;

  for (i = 0; i < n; i++) {
    if (m_osd_is_up (m, in[i]))
      out[k++] = in[i];
    else if (p->type == CEPH_POOL_TYPE_EC)
      out[k++] = CRUSH_ITEM_NONE;
  }
  return k;
}

static int same_osds (const struct ceph_osds *s, const int *osds, int n)
{
  int i;

  if (s->size != n)
    return 0;
  for (i = 0; i < n; i++)
    if (s->osds[i] != osds[i])
      return 0;
  return 1;
}

static void fmt_osds (char *buf, size_t cap, const struct ceph_osds *s)
{
  size_t len = 0;
  int    i;

  buf[0] = '\0';
  for (i = 0; i < s->size && i < CEPH_PG_MAX_SIZE && len + 16 < cap; i++)
    len += (size_t) snprintf (buf + len, cap - len, "%s%d", i > 0 ? "," : "", s->osds[i]);
}

static void check_one (const struct m_map *m, const struct m_pool *p, const struct ceph_pg *pgid,
                       const struct pg_result *r)
{
  const struct ceph_osds *up = &r->up, *acting = &r->acting;
  int  has_upmap = m_pgm_find (m->pg_upmap, m->n_pg_upmap, pgid->pool, pgid->seed);
  int  has_items = m_pgm_find (m->pg_upmap_items, m->n_pg_upmap_items, pgid->pool, pgid->seed);
  int  has_temp = m_pgm_find (m->pg_temp, m->n_pg_temp, pgid->pool, pgid->seed);
  int  rep = p->type == CEPH_POOL_TYPE_REP;
  int  expect[CEPH_PG_MAX_SIZE];
  char s_up[160], s_act[160];
  int  i, j, n, live = 0;

  fmt_osds (s_up, sizeof (s_up), up);
  fmt_osds (s_act, sizeof (s_act), acting);

  /* (1) */
  HEGEL_ASSERT (up->size >= 0 && up->size <= CEPH_PG_MAX_SIZE && acting->size >= 0 &&
                acting->size <= CEPH_PG_MAX_SIZE, "pg %llu.%x: sizes %d / %d",
                (unsigned long long) pgid->pool, pgid->seed, up->size, acting->size);
  HEGEL_ASSERT (osds_valid (up) && osds_valid (acting),
                "pg %llu.%x: invalid set: up [%s] primary %d, acting [%s] primary %d",
                (unsigned long long) pgid->pool, pgid->seed, s_up, up->primary, s_act,
                acting->primary);

  /* (2) */
  for (i = 0; i < up->size; i++) {
    if (!rep && up->osds[i] == CRUSH_ITEM_NONE)
      continue;
    live++;
    HEGEL_ASSERT (m_osd_is_up (m, up->osds[i]),
                  "pg %llu.%x (%s pool): up set [%s] holds osd %d, which is not up (state %#x)",
                  (unsigned long long) pgid->pool, pgid->seed, rep ? "replicated" : "erasure",
                  s_up, up->osds[i],
                  up->osds[i] >= 0 && (uint32_t) up->osds[i] < m->max_osd ? m->state[up->osds[i]]
                                                                          : 0u);
  }
  if (rep) {
    HEGEL_ASSERT (up->primary == (up->size > 0 ? up->osds[0] : -1),
                  "pg %llu.%x: replicated up set [%s] has primary %d",
                  (unsigned long long) pgid->pool, pgid->seed, s_up, up->primary);
  } else {
    int found = up->primary == -1 && live == 0;

    for (i = 0; i < up->size; i++)
      if (up->osds[i] != CRUSH_ITEM_NONE && up->osds[i] == up->primary)
        found = 1;
    HEGEL_ASSERT (found, "pg %llu.%x: erasure up set [%s] has primary %d",
                  (unsigned long long) pgid->pool, pgid->seed, s_up, up->primary);
  }

  /* (3) */
  if (has_upmap < 0 && has_items < 0) {
    HEGEL_ASSERT (up->size <= p->size, "pg %llu.%x: up set [%s] is larger than the pool's size %u",
                  (unsigned long long) pgid->pool, pgid->seed, s_up, (unsigned) p->size);
    for (i = 0; i < up->size; i++)
      for (j = i + 1; j < up->size; j++)
        HEGEL_ASSERT (up->osds[i] == CRUSH_ITEM_NONE || up->osds[i] != up->osds[j],
                      "pg %llu.%x: CRUSH mapped osd %d twice: [%s]",
                      (unsigned long long) pgid->pool, pgid->seed, up->osds[i], s_up);
  }

  /* (4) */
  if (has_upmap >= 0 && has_items < 0) {
    const struct m_pgm *e = &m->pg_upmap[has_upmap];
    int                 usable = 1;

    for (i = 0; i < e->len; i++)
      if (m->weight[e->v[i]] == 0 || m->aff[e->v[i]] != CEPH_OSD_DEFAULT_PRIMARY_AFFINITY)
        usable = 0;                      /* a target marked out voids the entry; a non-default */
    if (usable) {                        /* affinity may reorder the set */
      n = m_filter_up (m, p, e->v, e->len, expect);
      HEGEL_ASSERT (same_osds (up, expect, n),
                    "pg %llu.%x has a pg_upmap of %d OSDs, none marked out, but its up set is [%s]",
                    (unsigned long long) pgid->pool, pgid->seed, e->len, s_up);
    }
  }

  /* (5) */
  n = has_temp >= 0
        ? m_filter_up (m, p, m->pg_temp[has_temp].v, m->pg_temp[has_temp].len, expect) : 0;
  if (n > 0) {
    HEGEL_ASSERT (same_osds (acting, expect, n),
                  "pg %llu.%x has a pg_temp of %d OSDs, but its acting set is [%s]",
                  (unsigned long long) pgid->pool, pgid->seed, m->pg_temp[has_temp].len, s_act);
  } else {
    HEGEL_ASSERT (same_osds (acting, up->osds, up->size) && acting->primary == up->primary,
                  "pg %llu.%x has no usable pg_temp, but acting [%s] primary %d differs from up "
                  "[%s] primary %d", (unsigned long long) pgid->pool, pgid->seed, s_act,
                  acting->primary, s_up, up->primary);
  }
}

static void prop_map_valid_sets (hegel_testcase *tc)
{
  struct m_opts       o = { 0 };
  struct m_map       *m = hegel_alloc (tc, sizeof (*m));
  struct pg_result   *res = hegel_alloc (tc, MAX_RESULTS * sizeof (*res));
  struct ceph_osdmap *map, *map2;
  m_buf               b;
  char                note[160];
  long                base = shim_live_allocs;
  int                 n_res = 0, k, i;

  gen_map (tc, m, &o);
  mb_init (&b, tc, M_WIRE_CAP);
  enc_full (&b, m);
  snprintf (note, sizeof (note), "full map: struct_v %u, %u osds, %d pools, %d buckets, %u rules",
            (unsigned) m->client_v, m->max_osd, m->n_pools, m->crush.max_buckets,
            m->crush.max_rules);
  hegel_note (tc, note);

  map = t_decode_full (&b, m->msgr2);
  map2 = t_decode_full (&b, m->msgr2);
  HEGEL_ASSERT (!IS_ERR (map) && !IS_ERR (map2), "ceph_osdmap_decode rejected a valid map");

  /* the PGs: the first seeds of each pool (the ones the mapping tables use)
  ** and two raw seeds anywhere */
  for (k = 0; k < m->n_pools; k++) {
    const struct m_pool      *p = &m->pools[k];
    struct ceph_pg_pool_info *pi = ceph_pg_pool_by_id (map, (u64) p->id);
    int                       n_low = p->pg_num > 8 ? 8 : (int) p->pg_num;

    HEGEL_ASSERT (pi != NULL, "pool %lld not decoded", (long long) p->id);
    for (i = 0; i < n_low + 2 && n_res < MAX_RESULTS; i++) {
      struct pg_result *r = &res[n_res++];
      struct ceph_pg    pgid;

      r->raw.pool = (uint64_t) p->id;
      r->raw.seed = i < n_low ? (uint32_t) i : gen_u32 (tc);
      ceph_pg_to_up_acting_osds (map, pi, &r->raw, &r->up, &r->acting);
      raw_pg_to_pg (pi, &r->raw, &pgid);
      check_one (m, p, &pgid, r);
    }
  }

  /* (6) the same questions to a fresh map, last one first */
  for (i = n_res - 1; i >= 0; i--) {
    struct ceph_pg_pool_info *pi2 = ceph_pg_pool_by_id (map2, res[i].raw.pool);
    struct ceph_osds          up2, acting2;

    HEGEL_ASSERT (pi2 != NULL, "pool %llu missing from the second decode",
                  (unsigned long long) res[i].raw.pool);
    ceph_pg_to_up_acting_osds (map2, pi2, &res[i].raw, &up2, &acting2);
    HEGEL_ASSERT (same_osds (&up2, res[i].up.osds, res[i].up.size) &&
                  up2.primary == res[i].up.primary &&
                  same_osds (&acting2, res[i].acting.osds, res[i].acting.size) &&
                  acting2.primary == res[i].acting.primary,
                  "pg %llu.%x maps differently on a fresh map asked in another order: "
                  "up size %d primary %d vs %d / %d",
                  (unsigned long long) res[i].raw.pool, res[i].raw.seed, res[i].up.size,
                  res[i].up.primary, up2.size, up2.primary);
  }

  ceph_osdmap_destroy (map);
  ceph_osdmap_destroy (map2);
  HEGEL_ASSERT (shim_live_allocs == base, "%ld allocations still live after ceph_osdmap_destroy",
                shim_live_allocs - base);
}

int main (void)
{
  hegel_run_test_n (prop_map_valid_sets, 2000);
  return 0;
}
