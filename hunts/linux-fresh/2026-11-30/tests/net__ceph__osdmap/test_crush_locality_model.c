/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    net/ceph/osdmap.c  ceph_get_crush_locality(), get_immediate_parent(),
**            is_valid_crush_name(), crush_decode() (names and type names)
** Property:  for a device in a CRUSH hierarchy that is a tree, the locality
**            is the type id of the nearest ancestor bucket whose (type name,
**            bucket name) pair is one of the client's locations, and -1 when
**            no ancestor matches or the device is in no bucket.  A device
**            class shadow bucket (a name with '~', not [a-zA-Z0-9-_.]+) that
**            also holds the device is ignored, even at a lower bucket index.
** Contract:  osdmap.c:3092 comment on ceph_get_crush_locality; :3069 "ignore
**            per-class shadow hierarchy"; callers net/ceph/osd_client.c:1561
**            (pick_closest_replica, with an OSD id from the acting set) and
**            net/ceph/debugfs.c:94 (every OSD id below max_osd).
** Inputs:    the model's CRUSH map (root type 10, optional racks type 3,
**            hosts type 1: types grow towards the root, so "nearest matching
**            ancestor" and the comment's "lowest-valued bucket type" agree),
**            decoded by crush_decode; 0..3 locations, taken from real buckets
**            with now and then the wrong type name or a name no bucket has.
** Would catch: a parent search that stops at the shadow bucket; a name or
**            type-name lookup under the wrong id (bucket ids are negative);
**            returning the type of a non-matching ancestor.
** Artifact risk: none known.  A cyclic hierarchy would make the function
**            loop forever; the generator cannot produce one, and the wiki
**            lists that as a suspect, not this test. */

#include "model.h"

struct loc_sel {
  char type[M_NAME_MAX + 1];
  char name[M_NAME_MAX + 1];
};

static int type_index (uint16_t type)
{
  int t;

  for (t = 0; t < M_N_TYPES; t++)
    if (m_type_ids[t] == type)
      return t;
  return 0;
}

/* Turn one host into the pair Ceph has for a device class: the real bucket
** (kept in the tree, moved to a higher index) and a shadow copy holding the
** same devices under a name with '~'. */
static void add_shadow (hegel_testcase *tc, struct m_crush *c)
{
  int      hosts[M_MAX_BUCKETS];
  int      nh = 0, i, h, x, par, d;
  uint32_t j;

  for (i = 0; i < c->max_buckets; i++)
    if (c->b[i].exists && c->b[i].type == M_TYPE_HOST && c->b[i].parent >= 0)
      hosts[nh++] = i;
  if (nh == 0)
    return;
  if (!c->b[c->max_buckets - 1].exists)
    x = c->max_buckets - 1;
  else if (c->max_buckets < M_MAX_BUCKETS)
    x = c->max_buckets++;
  else
    return;

  h = hosts[hegel_draw_int (tc, 0, nh - 1)];
  par = c->b[h].parent;
  c->b[x] = c->b[h];
  for (j = 0; j < c->b[par].size; j++)
    if (c->b[par].items[j] == -1 - h)
      c->b[par].items[j] = -1 - x;
  for (d = 0; d < M_OSD_CAP; d++)
    if (c->dev_parent[d] == h)
      c->dev_parent[d] = x;
  strcpy (c->b[h].name, "s~hdd");
  c->b[h].parent = -1;
}

static int model_locality (const struct m_crush *c, int dev, const struct loc_sel *sel, int n_sel)
{
  int cur = dev < M_OSD_CAP ? c->dev_parent[dev] : -1;
  int i;

  while (cur >= 0) {
    const struct m_bucket *k = &c->b[cur];
    const char            *tname = c->type_name[type_index (k->type)];

    for (i = 0; i < n_sel; i++)
      if (strcmp (sel[i].type, tname) == 0 && strcmp (sel[i].name, k->name) == 0)
        return k->type;
    cur = k->parent;
  }
  return -1;
}

static void prop_crush_locality (hegel_testcase *tc)
{
  struct m_opts       o = { 0 };
  struct m_crush     *c = hegel_alloc (tc, sizeof (*c));
  struct loc_sel      sel[3];
  struct rb_root      locs = RB_ROOT;
  struct ceph_osdmap *map;
  struct crush_map   *crush;
  m_buf               b;
  t_wire              w;
  char                locstr[3 * (2 * M_NAME_MAX + 2) + 1];
  char                note[sizeof (locstr) + 64];
  long                base = shim_live_allocs;
  int                 n_dev = hegel_draw_int (tc, 1, M_MAX_OSD);
  int                 n_sel = 0, want, i, k, dev, ret;
  size_t              len = 0;

  o.allow_zero_weight_tree = 1;          /* nothing is mapped through CRUSH here */
  gen_crush (tc, c, n_dev, &o);
  if (hegel_draw_bool (tc))
    add_shadow (tc, c);

  /* the client's locations */
  want = hegel_draw_int (tc, 0, 3);
  for (i = 0; i < want; i++) {
    const struct m_bucket *bk = &c->b[hegel_draw_int (tc, 0, c->max_buckets - 1)];
    int                    wrong_type = hegel_draw_int (tc, 0, 3) == 0;
    int                    wrong_name = hegel_draw_int (tc, 0, 3) == 0;
    struct loc_sel         s;
    int                    dup = 0;

    if (!bk->exists)
      continue;
    strcpy (s.type, c->type_name[wrong_type ? 0 : type_index (bk->type)]);
    strcpy (s.name, wrong_name ? "nomatch" : bk->name);
    for (k = 0; k < n_sel; k++)
      if (strcmp (sel[k].type, s.type) == 0 && strcmp (sel[k].name, s.name) == 0)
        dup = 1;
    if (!dup)
      sel[n_sel++] = s;
  }
  locstr[0] = '\0';
  for (i = 0; i < n_sel; i++)
    len += (size_t) snprintf (locstr + len, sizeof (locstr) - len, "%s%s:%s", i > 0 ? "|" : "",
                              sel[i].type, sel[i].name);
  snprintf (note, sizeof (note), "%d devices, %d buckets, locations \"%s\"", n_dev,
            c->max_buckets, locstr);
  hegel_note (tc, note);

  mb_init (&b, tc, M_WIRE_CAP);
  enc_crush (&b, c);
  w = t_wire_new (b.buf, b.len);
  crush = crush_decode (w.p, w.p + w.n);
  t_wire_free (&w);
  HEGEL_ASSERT (!IS_ERR (crush), "crush_decode rejected a valid map: %ld", PTR_ERR (crush));

  map = ceph_osdmap_alloc ();
  HEGEL_ASSERT (map != NULL, "ceph_osdmap_alloc failed");
  ret = osdmap_set_crush (map, crush);
  HEGEL_ASSERT (ret == 0, "osdmap_set_crush: %d", ret);

  if (n_sel > 0) {
    size_t n = strlen (locstr) + 1;
    char  *heap = malloc (n);

    if (heap == NULL)
      hegel_health_fail ("out of memory");
    memcpy (heap, locstr, n);
    ret = ceph_parse_crush_location (heap, &locs);
    free (heap);
    HEGEL_ASSERT (ret == 0, "ceph_parse_crush_location (\"%s\") = %d", locstr, ret);
  }

  for (dev = 0; dev < n_dev + 3; dev++) {
    int got = ceph_get_crush_locality (map, dev, &locs);
    int expected = model_locality (c, dev, sel, n_sel);

    HEGEL_ASSERT (got == expected,
                  "locality of osd%d with locations \"%s\": %d, model %d (its bucket: index %d)",
                  dev, locstr, got, expected, dev < M_OSD_CAP ? c->dev_parent[dev] : -1);
  }

  ceph_clear_crush_locs (&locs);
  ceph_osdmap_destroy (map);
  HEGEL_ASSERT (shim_live_allocs == base, "%ld allocations leaked", shim_live_allocs - base);
}

int main (void)
{
  hegel_run_test_n (prop_crush_locality, 2000);
  return 0;
}
