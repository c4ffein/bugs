/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/ceph/osdmap.c  ceph_osdmap_decode(), osdmap_decode(),
**            get_osdmap_client_data_v(), decode_pools(), decode_pool(),
**            decode_pool_names(), decode_pg_temp(), decode_primary_temp(),
**            decode_primary_affinity(), decode_pg_upmap(), decode_pg_upmap_items(),
**            crush_decode() and its bucket / name / choose_args helpers,
**            ceph_osdmap_destroy(); net/ceph/decode.c ceph_decode_entity_addr(),
**            ceph_decode_entity_addrvec()
** Property:  a full map written field by field from a model decodes without
**            error into a struct ceph_osdmap that holds exactly the model:
**            every OSD's state, weight, address and primary affinity, every
**            pool field the client keeps (with the documented defaults for
**            what an older pool encoding lacks, and the pg masks), every
**            pg_temp / primary_temp / pg_upmap / pg_upmap_items entry, and
**            the whole CRUSH map (buckets of the five algorithms, rules,
**            names, tunables with their defaults, choose_args).  Destroying
**            the map frees every allocation.
** Contract:  the wire format is Ceph's (OSDMap::encode client data,
**            pg_pool_t, CrushWrapper::encode); osdmap.c states each version
**            gate in its decoders (struct_v >= 1 primary_temp, >= 2
**            primary_affinity, >= 3 erasure code profiles, >= 4 upmaps,
**            >= 5 32-bit states, >= 8 addrvecs; pool ev 7, 9, 15, 25 ...).
**            Caller: net/ceph/osd_client.c:4030 handle_one_map.
** Inputs:    client-data struct_v 0..9 (0 also in the pre-v7 16-bit layout),
**            pool ev 5..29, 0..10 OSDs, 0..3 pools, msgr1 or msgr2 client,
**            addresses as legacy or versioned entity_addr, alone or in a
**            vector behind an address of the other messenger type.
** Would catch: a version gate off by one (a field read from the wrong
**            offset shows up in every later field); the wrong address picked
**            from an addrvec; a pool default (min_size, tiers, resend epoch)
**            not applied for an old encoding; a tunable overwritten after
**            the CRUSH tail ends early; a leak in ceph_osdmap_destroy.
** Artifact risk: the encoder in model.h is this hunt's reading of the wire
**            format, not Ceph's code.  A red result that names a field the
**            decoder skips or an encoder length is to be checked against
**            Ceph's OSDMap.cc before it is called a kernel bug. */

#include "model.h"

static void prop_full_roundtrip (hegel_testcase *tc)
{
  struct m_opts       o = { 0 };
  struct m_map       *m = hegel_alloc (tc, sizeof (*m));
  struct ceph_osdmap *map;
  m_buf               b;
  char                note[160];
  long                base = shim_live_allocs;

  o.allow_zero_weight_tree = 1;          /* nothing is mapped through CRUSH here */
  o.primary_temp = 1;
  gen_map (tc, m, &o);
  mb_init (&b, tc, M_WIRE_CAP);
  enc_full (&b, m);
  snprintf (note, sizeof (note),
            "full map: client struct_v %u%s, %s, %u osds, %d pools, crush tail level %d, %zu bytes",
            (unsigned) m->client_v, m->old_header ? " (16-bit header)" : "",
            m->msgr2 ? "msgr2" : "msgr1", m->max_osd, m->n_pools, m->crush.tun_level, b.len);
  hegel_note (tc, note);

  map = t_decode_full (&b, m->msgr2);
  HEGEL_ASSERT (!IS_ERR (map), "ceph_osdmap_decode rejected a valid map: error %ld",
                PTR_ERR (map));
  check_map (map, m);

  ceph_osdmap_destroy (map);
  HEGEL_ASSERT (shim_live_allocs == base, "%ld allocations still live after ceph_osdmap_destroy",
                shim_live_allocs - base);
}

int main (void)
{
  hegel_run_test_n (prop_full_roundtrip, 2000);
  return 0;
}
