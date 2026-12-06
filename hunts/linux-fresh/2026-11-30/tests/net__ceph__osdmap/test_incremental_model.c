/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/ceph/osdmap.c  osdmap_apply_incremental(),
**            decode_new_up_state_weight(), osdmap_set_max_osd(),
**            osdmap_set_crush(), decode_new_pools(), decode_pool_names(),
**            decode_new_pg_temp(), decode_new_primary_temp(),
**            decode_new_primary_affinity(), decode_new_pg_upmap(),
**            decode_old_pg_upmap(), decode_new_pg_upmap_items(),
**            decode_old_pg_upmap_items(), set_primary_affinity()
** Property:  a decoded map that then takes 1..3 valid incrementals is, after
**            each of them, equal to a plain-array model that applied the
**            same changes: epoch + 1; flags / pool_max / max_osd replaced
**            only when not negative; a raised max_osd adds slots that do not
**            exist, are out, have no address and default affinity; pools
**            replaced (keeping their name) or added, renamed, removed;
**            new_weight, then new_state (an XOR; 0 means UP; EXISTS on an
**            existing OSD destroys it: state 0, no address, default
**            affinity), then new_up_client; pg_temp [] and primary_temp -1
**            remove, anything else replaces; pg_upmap / pg_upmap_items
**            replaced by new_*, dropped by old_*.  The function returns the
**            same map object, and destroying it frees everything.
** Contract:  osdmap.c:1847 comment ("Need to apply in the (new_weight,
**            new_state, new_up_client) order"); :1206 ("The new elements are
**            properly initialized"); :1454 / :1493 (the removal encodings);
**            caller net/ceph/osd_client.c:4026 handle_one_map, which keeps
**            using the returned map.
** Inputs:    the model's full map (struct_v 0..9), then incrementals of any
**            struct_v 0..9 (so 8-bit or 32-bit states, entity_addr or
**            addrvec), each with 0..3 entries per section, OSD ids below the
**            new max_osd, now and then a whole new CRUSH map.
** Would catch: sections applied in wire order (an OSD marked up and
**            destroyed in one incremental ends up wrong); a shrink that
**            keeps stale slots a later raise exposes; affinity lost or not
**            defaulted when max_osd changes; a removal encoding that inserts
**            instead; an existing pool's name dropped on update.
** Artifact risk: as test_full_decode_roundtrip.c — the encoder is this
**            hunt's reading of OSDMap::Incremental::encode. */

#include "inc.h"

static void prop_incremental_model (hegel_testcase *tc)
{
  struct m_opts       o = { 0 };
  struct m_map       *m = hegel_alloc (tc, sizeof (*m));
  struct ceph_osdmap *map, *res;
  m_buf               b;
  char                note[160];
  long                base = shim_live_allocs;
  int                 n_inc, k;

  o.allow_zero_weight_tree = 1;          /* nothing is mapped through CRUSH here */
  o.primary_temp = 1;
  gen_map (tc, m, &o);
  mb_init (&b, tc, M_WIRE_CAP);
  enc_full (&b, m);
  map = t_decode_full (&b, m->msgr2);
  HEGEL_ASSERT (!IS_ERR (map), "ceph_osdmap_decode rejected a valid map: error %ld",
                PTR_ERR (map));
  check_map (map, m);

  n_inc = hegel_draw_int (tc, 1, 3);
  for (k = 0; k < n_inc; k++) {
    b.len = 0;
    gen_inc (tc, m, &b, &o);
    snprintf (note, sizeof (note), "incremental %d: to epoch %u, max_osd %u, %d pools, %zu bytes",
              k, m->epoch, m->max_osd, m->n_pools, b.len);
    hegel_note (tc, note);

    res = t_apply_inc (map, b.buf, b.len, m->msgr2);
    HEGEL_ASSERT (!IS_ERR (res), "osdmap_apply_incremental rejected valid incremental %d: error %ld",
                  k, PTR_ERR (res));
    HEGEL_ASSERT (res == map, "incremental %d without a full map returned another map object", k);
    check_map_state (map, m);
    HEGEL_ASSERT (map->crush != NULL, "no CRUSH map after incremental %d", k);
    check_crush (map->crush, &m->crush);
  }

  ceph_osdmap_destroy (map);
  HEGEL_ASSERT (shim_live_allocs == base, "%ld allocations still live after ceph_osdmap_destroy",
                shim_live_allocs - base);
}

int main (void)
{
  hegel_run_test_n (prop_incremental_model, 2000);
  return 0;
}
