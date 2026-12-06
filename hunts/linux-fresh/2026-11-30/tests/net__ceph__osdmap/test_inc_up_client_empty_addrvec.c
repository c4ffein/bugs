/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/ceph/osdmap.c  decode_new_up_state_weight() (the
**            new_up_client pass), with net/ceph/decode.c
**            ceph_decode_entity_addrvec()
** Property:  after an incremental whose new_up_client names osdA with an
**            address and then osdB with an empty address vector, osdA holds
**            its address and osdB's address is either all zero (what a full
**            map gives an OSD with an empty vector) or what it was before —
**            never bytes the message did not carry for osdB.
** Contract:  decode.c:139 ceph_decode_entity_addrvec returns 0 for an empty
**            vector ("normal -- e.g. unused OSD id/slot") and for a single
**            all-zero address, in both cases without writing *addr;
**            osdmap.c:1749 (full map) decodes into the zero-initialized
**            map->osd_addr[i], osdmap.c:1954 (incremental) into a stack
**            variable that is then copied into the map.  Users of the
**            address: net/ceph/osd_client.c:4073 (compares it with the
**            connection's peer address and reopens the connection).
** Inputs:    a valid full map with at least two OSDs; an incremental of
**            client-data struct_v 7..9 (the versions with address vectors)
**            that changes nothing else; the map and the message come off the
**            wire (monitor or OSD), so the vector's length is not the
**            client's to choose.
** Would catch: the stack variable copied into map->osd_addr[osdB] without
**            having been written — in practice osdA's address, left there by
**            the previous loop iteration.
** Artifact risk: the garbage is whatever the stack slot holds; if a build
**            happens to leave zeros there the test passes without the code
**            being right.  It cannot fail on correct code.  A monitor does
**            not put an OSD without addresses in new_up_client, so this is a
**            hardening finding about a malformed incremental. */

#include "inc.h"

static void prop_empty_addrvec (hegel_testcase *tc)
{
  static const uint8_t zero[136];
  struct m_opts        o = { 0 };
  struct m_map        *m = hegel_alloc (tc, sizeof (*m));
  struct ceph_osdmap  *map, *res;
  struct m_addr        xa;
  uint8_t              img_a[136], old_b[136];
  m_buf                b;
  char                 note[160];
  long                 base = shim_live_allocs;
  uint32_t             up = CEPH_OSD_EXISTS | CEPH_OSD_UP;
  int                  osd_a, osd_b, v;

  o.allow_zero_weight_tree = 1;          /* nothing is mapped through CRUSH here */
  o.min_osd = 2;
  gen_map (tc, m, &o);
  mb_init (&b, tc, M_WIRE_CAP);
  enc_full (&b, m);
  map = t_decode_full (&b, m->msgr2);
  HEGEL_ASSERT (!IS_ERR (map), "ceph_osdmap_decode rejected a valid map: error %ld",
                PTR_ERR (map));

  osd_a = hegel_draw_int (tc, 0, (int) m->max_osd - 1);
  osd_b = hegel_draw_int (tc, 0, (int) m->max_osd - 2);
  if (osd_b >= osd_a)
    osd_b++;
  v = hegel_draw_int (tc, 7, 9);
  gen_addr (tc, &xa, 1);
  m_addr_image (&xa, m->msgr2, 1, img_a);
  memcpy (old_b, &map->osd_addr[osd_b], 136);
  snprintf (note, sizeof (note),
            "incremental struct_v %d: new_up_client = { osd%d: an address, osd%d: [] }, %u osds", v,
            osd_a, osd_b, m->max_osd);
  hegel_note (tc, note);

  b.len = 0;
  enc_header (&b, (uint8_t) v, 0);
  mb_raw (&b, m->fsid, 16);
  mb_u32 (&b, m->epoch + 1);
  mb_raw (&b, m->modified, 8);
  mb_u64 (&b, (uint64_t) -1);            /* new_pool_max: unchanged */
  mb_u32 (&b, (uint32_t) -1);            /* new_flags: unchanged */
  mb_u32 (&b, 0);                        /* no full map */
  mb_u32 (&b, 0);                        /* no new crush */
  mb_u32 (&b, (uint32_t) -1);            /* new_max_osd: unchanged */
  mb_u32 (&b, 0);                        /* new_pools */
  mb_u32 (&b, 0);                        /* new_pool_names */
  mb_u32 (&b, 0);                        /* old_pools */
  mb_u32 (&b, 2);                        /* new_up_client */
  mb_u32 (&b, (uint32_t) osd_a);
  enc_osd_addr (&b, &xa, m->msgr2, 1);
  mb_u32 (&b, (uint32_t) osd_b);
  mb_u8 (&b, 2);                         /*   addrvec marker */
  mb_u32 (&b, 0);                        /*   no addresses */
  mb_u32 (&b, 0);                        /* new_state */
  mb_u32 (&b, 0);                        /* new_weight */
  mb_u32 (&b, 0);                        /* new_pg_temp */
  mb_u32 (&b, 0);                        /* new_primary_temp */
  mb_u32 (&b, 0);                        /* new_primary_affinity */
  mb_u32 (&b, 0);                        /* new_erasure_code_profiles */
  mb_u32 (&b, 0);                        /* old_erasure_code_profiles */
  mb_u32 (&b, 0);                        /* new_pg_upmap */
  mb_u32 (&b, 0);                        /* old_pg_upmap */
  mb_u32 (&b, 0);                        /* new_pg_upmap_items */
  mb_u32 (&b, 0);                        /* old_pg_upmap_items */

  res = t_apply_inc (map, b.buf, b.len, m->msgr2);
  HEGEL_ASSERT (!IS_ERR (res), "osdmap_apply_incremental rejected the incremental: error %ld",
                PTR_ERR (res));
  HEGEL_ASSERT (res == map, "the incremental returned another map object");

  HEGEL_ASSERT ((map->osd_state[osd_a] & up) == up && (map->osd_state[osd_b] & up) == up,
                "new_up_client OSDs not marked up: states %#x and %#x", map->osd_state[osd_a],
                map->osd_state[osd_b]);
  HEGEL_ASSERT (memcmp (&map->osd_addr[osd_a], img_a, 136) == 0,
                "osd%d: the address from new_up_client was not stored", osd_a);
  HEGEL_ASSERT (memcmp (&map->osd_addr[osd_b], zero, 136) == 0 ||
                memcmp (&map->osd_addr[osd_b], old_b, 136) == 0,
                "osd%d came up with an empty address vector, and its address is now neither "
                "empty nor what it was: type %u nonce %#x family %u%s", osd_b,
                (unsigned) map->osd_addr[osd_b].type, (unsigned) map->osd_addr[osd_b].nonce,
                (unsigned) map->osd_addr[osd_b].in_addr.ss_family,
                memcmp (&map->osd_addr[osd_b], img_a, 136) == 0 ? " (it is osdA's address)" : "");

  ceph_osdmap_destroy (map);
  HEGEL_ASSERT (shim_live_allocs == base, "%ld allocations still live after ceph_osdmap_destroy",
                shim_live_allocs - base);
}

int main (void)
{
  hegel_run_test_n (prop_empty_addrvec, 1000);
  return 0;
}
