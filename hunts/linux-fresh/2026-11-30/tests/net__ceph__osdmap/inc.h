/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Incremental OSD maps for the model in model.h: gen_inc () draws one, writes
** it in wire order and applies it to the model in the order osdmap.c documents
** above decode_new_up_state_weight (): new_weight, then new_state, then
** new_up_client — the wire carries them the other way round.
**
** Only incrementals a monitor can send: the epoch is the map's + 1, OSD ids
** are below the (new) max_osd, an OSD that comes up has an address. */
#ifndef OSDMAP_INC_H
#define OSDMAP_INC_H

#include "model.h"

static void m_osd_reset (struct m_map *m, uint32_t i)
{
  m->state[i] = 0;
  m->weight[i] = CEPH_OSD_OUT;
  m->aff[i] = CEPH_OSD_DEFAULT_PRIMARY_AFFINITY;
  memset (m->addr_img[i], 0, 136);
}

/* a pgid: one the table already has, or any */
static void gen_inc_pgid (hegel_testcase *tc, const struct m_pgm *l, int n, int prefer_existing,
                          struct m_pgm *e)
{
  if (n > 0 && (prefer_existing || hegel_draw_bool (tc))) {
    int at = hegel_draw_int (tc, 0, n - 1);

    e->pool = l[at].pool;
    e->seed = l[at].seed;
  } else {
    e->pool = (uint64_t) hegel_draw_int (tc, 0, 9);
    e->seed = (uint32_t) hegel_draw_int (tc, 0, 7);
  }
}

/* new_pg_temp / new_primary_temp / new_pg_upmap / new_pg_upmap_items */
static void gen_inc_new_pgms (hegel_testcase *tc, const struct m_map *m, m_buf *b,
                              struct m_pgm *l, int *n, int kind)
{
  int cnt = m->max_osd > 0 ? hegel_draw_int (tc, 0, 2) : 0;
  int k;

  mb_u32 (b, (uint32_t) cnt);
  for (k = 0; k < cnt; k++) {
    struct m_pgm e;

    gen_inc_pgid (tc, l, *n, *n >= M_PGM_CAP - 1, &e);
    gen_pgm_payload (tc, &e, kind, m->max_osd, 0);
    if (kind == M_PRIMARY_TEMP && hegel_draw_int (tc, 0, 2) == 0)
      e.v[0] = -1;                              /* new_primary_temp: -1 removes */
    enc_pgm (b, &e, kind);
    if ((kind == M_PG_TEMP && e.len == 0) ||    /* new_pg_temp: [] removes */
        (kind == M_PRIMARY_TEMP && e.v[0] == -1))
      m_pgm_del (l, n, e.pool, e.seed);
    else
      m_pgm_put (l, n, &e);                     /* an empty pg_upmap[_items] is stored as such */
  }
}

/* old_pg_upmap / old_pg_upmap_items: pgids to drop */
static void gen_inc_old_pgms (hegel_testcase *tc, m_buf *b, struct m_pgm *l, int *n)
{
  int cnt = hegel_draw_int (tc, 0, 2);
  int k;

  mb_u32 (b, (uint32_t) cnt);
  for (k = 0; k < cnt; k++) {
    struct m_pgm e;

    gen_inc_pgid (tc, l, *n, 0, &e);
    enc_pgid (b, e.pool, e.seed);
    m_pgm_del (l, n, e.pool, e.seed);
  }
}

static void gen_inc (hegel_testcase *tc, struct m_map *m, m_buf *b, const struct m_opts *o)
{
  struct { int32_t osd; struct m_addr a; } up[2];
  struct { int32_t osd; uint32_t x; }      st[3];
  struct { int32_t osd; uint32_t w; }      wt[3];
  uint8_t  v = (uint8_t) hegel_draw_int (tc, 0, 9);
  int      old_header = v == 0 && hegel_draw_bool (tc);
  int      vec = v >= 7;
  int      nu = 0, ns = 0, nw = 0;
  int      cnt, k;
  uint32_t i;

  enc_header (b, v, old_header);
  mb_raw (b, m->fsid, 16);
  mb_u32 (b, m->epoch + 1);
  hegel_draw_bytes (tc, 8, 8, m->modified, 8);
  mb_raw (b, m->modified, 8);

  if (hegel_draw_bool (tc)) {                   /* new_pool_max: negative = unchanged */
    mb_u64 (b, (uint64_t) -1);
  } else {
    m->pool_max = (uint32_t) hegel_draw_int (tc, 0, 100);
    mb_u64 (b, m->pool_max);
  }
  if (hegel_draw_bool (tc)) {                   /* new_flags: negative = unchanged */
    mb_u32 (b, (uint32_t) -1);
  } else {
    m->flags = (uint32_t) hegel_draw_int (tc, 0, INT_MAX);
    mb_u32 (b, m->flags);
  }
  mb_u32 (b, 0);                                /* no full map inside */

  if (hegel_draw_int (tc, 0, 3) == 0) {         /* a new CRUSH map */
    size_t len_at = mb_hole32 (b);
    size_t start = b->len;

    gen_crush (tc, &m->crush, (int) m->max_osd, o);
    enc_crush (b, &m->crush);
    mb_fill32 (b, len_at, (uint32_t) (b->len - start));
  } else {
    mb_u32 (b, 0);
  }

  if (hegel_draw_int (tc, 0, 2) != 0) {         /* new_max_osd: negative = unchanged */
    mb_u32 (b, (uint32_t) -1);
  } else {
    uint32_t nm = (uint32_t) hegel_draw_int (tc, 0, M_OSD_CAP);

    mb_u32 (b, nm);
    for (i = nm; i < M_OSD_CAP; i++)            /* slots above the new max are gone; a later */
      m_osd_reset (m, i);                       /* raise brings them back initialized */
    m->max_osd = nm;
  }
  m->epoch++;

  cnt = hegel_draw_int (tc, 0, 2);              /* new_pools: replace or add */
  mb_u32 (b, (uint32_t) cnt);
  for (k = 0; k < cnt; k++) {
    struct m_pool np;
    int64_t       id;
    int           at;

    if (m->n_pools > 0 && (m->n_pools >= M_POOL_CAP || hegel_draw_bool (tc)))
      id = m->pools[hegel_draw_int (tc, 0, m->n_pools - 1)].id;
    else
      id = hegel_draw_int (tc, 0, 30);
    gen_pool (tc, &np, id, &m->crush, o);
    mb_u64 (b, (uint64_t) id);
    enc_pool (b, &np);
    at = m_pool_find (m, id);
    if (at >= 0) {                              /* an existing pool keeps its name */
      np.has_name = m->pools[at].has_name;
      memcpy (np.name, m->pools[at].name, sizeof (np.name));
      m->pools[at] = np;
    } else {
      m->pools[m->n_pools] = np;
      m->n_pools++;
    }
  }

  cnt = hegel_draw_int (tc, 0, 2);              /* new_pool_names: for pools the map has */
  mb_u32 (b, (uint32_t) cnt);
  for (k = 0; k < cnt; k++) {
    char    name[M_NAME_MAX + 1];
    int64_t id;
    int     at;

    if (m->n_pools > 0 && hegel_draw_bool (tc))
      id = m->pools[hegel_draw_int (tc, 0, m->n_pools - 1)].id;
    else
      id = hegel_draw_int (tc, 0, 30);
    gen_name (tc, name);
    mb_u64 (b, (uint64_t) id);
    mb_str (b, name);
    at = m_pool_find (m, id);
    if (at >= 0) {
      m->pools[at].has_name = 1;
      memcpy (m->pools[at].name, name, sizeof (name));
    }
  }

  cnt = hegel_draw_int (tc, 0, 1);              /* old_pools */
  mb_u32 (b, (uint32_t) cnt);
  for (k = 0; k < cnt; k++) {
    int64_t id;
    int     at;

    if (m->n_pools > 0 && hegel_draw_bool (tc))
      id = m->pools[hegel_draw_int (tc, 0, m->n_pools - 1)].id;
    else
      id = hegel_draw_int (tc, 0, 30);
    mb_u64 (b, (uint64_t) id);
    at = m_pool_find (m, id);
    if (at >= 0) {
      m->pools[at] = m->pools[m->n_pools - 1];
      m->n_pools--;
    }
  }

  /* new_up_client, new_state, new_weight */
  if (m->max_osd > 0) {
    nu = hegel_draw_int (tc, 0, 2);
    ns = hegel_draw_int (tc, 0, 3);
    nw = hegel_draw_int (tc, 0, 3);
  }
  for (k = 0; k < nu; k++) {
    up[k].osd = hegel_draw_int (tc, 0, (int) m->max_osd - 1);
    gen_addr (tc, &up[k].a, 1);
  }
  for (k = 0; k < ns; k++) {
    st[k].osd = hegel_draw_int (tc, 0, (int) m->max_osd - 1);
    st[k].x = (uint32_t) hegel_draw_int (tc, 0, 15);      /* 0 stands for UP */
    if (v >= 5 && hegel_draw_int (tc, 0, 7) == 0)
      st[k].x |= 0x100;
  }
  for (k = 0; k < nw; k++) {
    wt[k].osd = hegel_draw_int (tc, 0, (int) m->max_osd - 1);
    wt[k].w = hegel_draw_bool (tc) ? CEPH_OSD_IN : (uint32_t) hegel_draw_int (tc, 0, 0x10000);
  }
  mb_u32 (b, (uint32_t) nu);
  for (k = 0; k < nu; k++) {
    mb_u32 (b, (uint32_t) up[k].osd);
    enc_osd_addr (b, &up[k].a, m->msgr2, vec);
  }
  mb_u32 (b, (uint32_t) ns);
  for (k = 0; k < ns; k++) {
    mb_u32 (b, (uint32_t) st[k].osd);
    if (v >= 5)
      mb_u32 (b, st[k].x);
    else
      mb_u8 (b, (uint8_t) st[k].x);
  }
  mb_u32 (b, (uint32_t) nw);
  for (k = 0; k < nw; k++) {
    mb_u32 (b, (uint32_t) wt[k].osd);
    mb_u32 (b, wt[k].w);
  }
  /* the model, in the documented order */
  for (k = 0; k < nw; k++) {
    m->weight[wt[k].osd] = wt[k].w;
    if (wt[k].w != 0) {                         /* marked in: EXISTS, no longer AUTOOUT or NEW */
      m->state[wt[k].osd] |= CEPH_OSD_EXISTS;
      m->state[wt[k].osd] &= ~(uint32_t) (CEPH_OSD_AUTOOUT | CEPH_OSD_NEW);
    }
  }
  for (k = 0; k < ns; k++) {
    uint32_t x = st[k].x != 0 ? st[k].x : CEPH_OSD_UP;
    int32_t  osd = st[k].osd;

    if ((m->state[osd] & CEPH_OSD_EXISTS) && (x & CEPH_OSD_EXISTS)) {
      m->state[osd] = 0;                        /* the OSD is destroyed; its weight stays */
      m->aff[osd] = CEPH_OSD_DEFAULT_PRIMARY_AFFINITY;
      memset (m->addr_img[osd], 0, 136);
    } else {
      m->state[osd] ^= x;
    }
  }
  for (k = 0; k < nu; k++) {
    m->state[up[k].osd] |= CEPH_OSD_EXISTS | CEPH_OSD_UP;
    m_addr_image (&up[k].a, m->msgr2, vec, m->addr_img[up[k].osd]);
  }

  gen_inc_new_pgms (tc, m, b, m->pg_temp, &m->n_pg_temp, M_PG_TEMP);
  if (v >= 1)
    gen_inc_new_pgms (tc, m, b, m->primary_temp, &m->n_primary_temp, M_PRIMARY_TEMP);
  if (v >= 2) {                                 /* new_primary_affinity */
    cnt = m->max_osd > 0 ? hegel_draw_int (tc, 0, 2) : 0;
    mb_u32 (b, (uint32_t) cnt);
    for (k = 0; k < cnt; k++) {
      uint32_t osd = (uint32_t) hegel_draw_int (tc, 0, (int) m->max_osd - 1);
      uint32_t aff = (uint32_t) hegel_draw_int (tc, 0, 0x10000);

      mb_u32 (b, osd);
      mb_u32 (b, aff);
      m->aff[osd] = aff;
    }
  }
  if (v >= 3) {
    enc_ec_profiles (b, hegel_draw_int (tc, 0, 1));       /* new_erasure_code_profiles */
    cnt = hegel_draw_int (tc, 0, 1);                      /* old_erasure_code_profiles */
    mb_u32 (b, (uint32_t) cnt);
    for (k = 0; k < cnt; k++)
      mb_str (b, "old");
  }
  if (v >= 4) {
    gen_inc_new_pgms (tc, m, b, m->pg_upmap, &m->n_pg_upmap, M_PG_UPMAP);
    gen_inc_old_pgms (tc, b, m->pg_upmap, &m->n_pg_upmap);
    gen_inc_new_pgms (tc, m, b, m->pg_upmap_items, &m->n_pg_upmap_items, M_PG_UPMAP_ITEMS);
    gen_inc_old_pgms (tc, b, m->pg_upmap_items, &m->n_pg_upmap_items);
  }
  mb_zero (b, (size_t) hegel_draw_int (tc, 0, 4));        /* later sections: ignored */
}

/* Apply an incremental from an exact-size heap buffer.  Returns the kernel's
** result: the map itself, a new map, or an ERR_PTR. */
static struct ceph_osdmap *t_apply_inc (struct ceph_osdmap *map, const uint8_t *buf, size_t len,
                                        int msgr2)
{
  t_wire              w = t_wire_new (buf, len);
  void               *p = w.p;
  struct ceph_osdmap *res = osdmap_apply_incremental (&p, w.p + w.n, msgr2 != 0, map);

  t_wire_free (&w);
  return res;
}

#endif /* OSDMAP_INC_H */
