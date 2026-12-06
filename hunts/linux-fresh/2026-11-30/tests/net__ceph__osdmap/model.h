/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* A model of an OSD map (plain structs and arrays), a generator for it, an
** encoder that writes it in the wire format net/ceph/osdmap.c decodes (full
** maps and incrementals, every client-data version the decoder accepts), and
** checkers that compare a decoded struct ceph_osdmap with the model.
**
** The generator only builds maps a monitor can produce: bucket ids are
** -1-index, every bucket item names an existing bucket or a device below
** max_devices, the hierarchy is a tree, tree buckets are laid out the way
** Ceph's crush builder lays them out (num_nodes = 1 << depth, a node's weight
** is the sum of the leaves under it), pool types are replicated or erasure,
** pg_num >= 1, OSD ids in the per-PG mappings are below max_osd.
**
** The wire format is written from the decoder's point of view (the kernel has
** no encoder to compare with), so a round trip here checks the decoder against
** an independent statement of the format, version gates included. */
#ifndef OSDMAP_MODEL_H
#define OSDMAP_MODEL_H

#include "common.h"

_Static_assert (sizeof (struct ceph_entity_addr) == 136,
                "ceph_entity_addr: type, nonce and a 128-byte sockaddr_storage");

#define M_MAX_OSD      10     /* OSDs in a generated full map */
#define M_OSD_CAP      14     /* ... after incrementals raised max_osd */
#define M_MAX_POOLS    3
#define M_POOL_CAP     10
#define M_MAX_PGM      3      /* entries per PG mapping table in a full map */
#define M_PGM_CAP      16
#define M_PGM_LEN      4      /* OSDs (or pairs) per entry */
#define M_MAX_BUCKETS  8
#define M_MAX_ITEMS    8      /* <= 64: a tree bucket's num_nodes is a u8 */
#define M_MAX_RULES    3
#define M_MAX_STEPS    6
#define M_NAME_MAX     10
#define M_WIRE_CAP     (64 * 1024)

/* ---- byte writer (little-endian, as the wire) ---- */

typedef struct {
  uint8_t *buf;
  size_t   len;
  size_t   cap;
} m_buf;

static void mb_init (m_buf *b, hegel_testcase *tc, size_t cap)
{
  b->buf = hegel_alloc (tc, cap);
  b->len = 0;
  b->cap = cap;
}

static void mb_raw (m_buf *b, const void *src, size_t n)
{
  if (n > b->cap - b->len) {
    hegel_health_fail ("model encoder: wire buffer too small");
    return;
  }
  if (n > 0)
    memcpy (b->buf + b->len, src, n);
  b->len += n;
}

static void mb_zero (m_buf *b, size_t n)
{
  if (n > b->cap - b->len) {
    hegel_health_fail ("model encoder: wire buffer too small");
    return;
  }
  memset (b->buf + b->len, 0, n);
  b->len += n;
}

static void mb_u8 (m_buf *b, uint8_t v)
{
  mb_raw (b, &v, 1);
}

static void mb_u16 (m_buf *b, uint16_t v)
{
  uint8_t x[2];

  x[0] = (uint8_t) (v & 0xff);
  x[1] = (uint8_t) (v >> 8);
  mb_raw (b, x, 2);
}

static void mb_u32 (m_buf *b, uint32_t v)
{
  uint8_t x[4];
  int     i;

  for (i = 0; i < 4; i++)
    x[i] = (uint8_t) (v >> (8 * i));
  mb_raw (b, x, 4);
}

static void mb_u64 (m_buf *b, uint64_t v)
{
  uint8_t x[8];
  int     i;

  for (i = 0; i < 8; i++)
    x[i] = (uint8_t) (v >> (8 * i));
  mb_raw (b, x, 8);
}

static void mb_str (m_buf *b, const char *s)
{
  size_t n = strlen (s);

  mb_u32 (b, (uint32_t) n);
  mb_raw (b, s, n);
}

/* a u32 to fill in later (a length prefix) */
static size_t mb_hole32 (m_buf *b)
{
  size_t off = b->len;

  mb_u32 (b, 0);
  return off;
}

static void mb_fill32 (m_buf *b, size_t off, uint32_t v)
{
  int i;

  if (off + 4 > b->len)
    return;
  for (i = 0; i < 4; i++)
    b->buf[off + i] = (uint8_t) (v >> (8 * i));
}

/* ---- the model ---- */

struct m_addr {
  int      present;        /* 0: the OSD has no address (an unused slot) */
  int      legacy_wire;    /* encode with the legacy marker where that is the client's type */
  int      decoy;          /* an address of the other messenger type comes first in the vector */
  uint32_t nonce;
  uint16_t family;         /* AF_INET or AF_INET6 */
  uint8_t  data[26];       /* the sockaddr after ss_family */
};

struct m_pool {
  int64_t  id;
  uint8_t  ev;             /* encoding version on the wire, 5..29 */
  /* the values the decoder must end up with */
  uint8_t  type, size, min_size, crush_ruleset, object_hash;
  uint32_t pg_num, pgp_num;
  uint64_t flags;
  int64_t  read_tier, write_tier;
  uint32_t lfrr;           /* last_force_request_resend */
  /* wire-only: skipped by the decoder */
  uint32_t lfrr_old;       /* the pre-luminous field when ev >= 25 */
  int      n_snaps, n_removed, n_tiers, n_props, pad;
  int      has_name;
  char     name[M_NAME_MAX + 1];
};

struct m_pgm {             /* one entry of pg_temp / primary_temp / pg_upmap / pg_upmap_items */
  uint64_t pool;
  uint32_t seed;
  int      len;            /* OSDs, or pairs; unused for primary_temp */
  int32_t  v[2 * M_PGM_LEN];
};

enum { M_PG_TEMP, M_PRIMARY_TEMP, M_PG_UPMAP, M_PG_UPMAP_ITEMS };

struct m_bucket {
  int      exists;
  uint8_t  alg, hash;
  uint16_t type;
  uint32_t weight;                    /* sum of the item weights */
  uint32_t size;
  int32_t  items[M_MAX_ITEMS];
  uint32_t iw[M_MAX_ITEMS];           /* item weights, 16.16 */
  uint32_t straws[M_MAX_ITEMS];
  int      parent;                    /* index of the bucket that holds this one, -1: none */
  int      has_name;
  char     name[M_NAME_MAX + 1];
  /* this bucket's entry in the choose_args map, if the map is on the wire */
  uint32_t ca_ws;                     /* weight sets, 0..2 */
  uint32_t ca_w[2][M_MAX_ITEMS];
  int      ca_has_ids;
  int32_t  ca_id[M_MAX_ITEMS];
};

struct m_step {
  uint32_t op;
  int32_t  arg1, arg2;
};

struct m_rule {
  int           exists;
  uint8_t       ruleset, type, min_size, max_size;
  uint32_t      len;
  struct m_step s[M_MAX_STEPS];
};

#define M_TYPE_OSD   0
#define M_TYPE_HOST  1
#define M_TYPE_RACK  3
#define M_TYPE_ROOT  10
#define M_N_TYPES    4

struct m_crush {
  int32_t         max_buckets;
  uint32_t        max_rules;
  int32_t         max_devices;
  struct m_bucket b[M_MAX_BUCKETS];
  struct m_rule   r[M_MAX_RULES];
  int             dev_parent[M_OSD_CAP];     /* index of the bucket holding device d, -1: none */
  char            type_name[M_N_TYPES][M_NAME_MAX + 1];
  int             n_rule_names;
  /* how much of the optional tail is on the wire: 0 nothing, 1 the three
  ** tries, 2 + chooseleaf_descend_once, 3 + chooseleaf_vary_r, 4 + straw_calc
  ** version and allowed algs, 5 + chooseleaf_stable, 6 + device classes,
  ** 7 + choose_args */
  int             tun_level;
  uint32_t        choose_local_tries, choose_local_fallback_tries, choose_total_tries;
  uint32_t        chooseleaf_descend_once;
  uint8_t         chooseleaf_vary_r, chooseleaf_stable;
  int             n_class;
  int64_t         ca_index;                  /* choose_args_index of the one arg map */
};

static const uint16_t m_type_ids[M_N_TYPES] = { M_TYPE_OSD, M_TYPE_HOST, M_TYPE_RACK, M_TYPE_ROOT };

struct m_map {
  uint8_t        client_v;        /* struct_v of the client-data section; 0 is the pre-v7 layout */
  int            old_header;      /* client_v 0 written as the old 16-bit version (6) */
  int            msgr2;           /* the client's messenger: picks the address out of an addrvec */
  uint8_t        fsid[16];
  uint32_t       epoch;
  uint8_t        created[8], modified[8];
  uint32_t       pool_max, flags, max_osd;
  uint32_t       state[M_OSD_CAP], weight[M_OSD_CAP], aff[M_OSD_CAP];
  struct m_addr  addr[M_OSD_CAP];            /* how the full map encodes it */
  uint8_t        addr_img[M_OSD_CAP][136];   /* the struct ceph_entity_addr the decoder must hold */
  int            wire_aff;                   /* the full map carries a primary_affinity array */
  int            n_pools;
  struct m_pool  pools[M_POOL_CAP];
  int            n_pg_temp, n_primary_temp, n_pg_upmap, n_pg_upmap_items;
  struct m_pgm   pg_temp[M_PGM_CAP], primary_temp[M_PGM_CAP];
  struct m_pgm   pg_upmap[M_PGM_CAP], pg_upmap_items[M_PGM_CAP];
  int            n_ec_profiles, pad;
  struct m_crush crush;
};

struct m_opts {
  int allow_zero_weight_tree;   /* keep tree buckets whose weights are all zero and whose size is
                                ** not a power of two (see test_crush_tree_zero_weight.c) */
  int primary_temp;             /* generate primary_temp entries */
  int max_pg_num;               /* 0: up to 65536 */
  int min_osd;                  /* at least this many OSD slots (<= M_MAX_OSD) */
  int min_pools;                /* at least this many pools (<= M_MAX_POOLS) */
  int min_client_v;             /* client-data struct_v at least this (<= 9) */
};

/* ---- small generators ---- */

static uint32_t gen_u32 (hegel_testcase *tc)
{
  return (uint32_t) hegel_draw_u64 (tc, 0, UINT32_MAX);
}

static void gen_name (hegel_testcase *tc, char *out)
{
  int n = hegel_draw_int (tc, 1, M_NAME_MAX);
  int i;

  for (i = 0; i < n; i++)
    out[i] = (char) ('a' + hegel_draw_int (tc, 0, 25));
  out[n] = '\0';
}

/* a 16.16 weight: out, in, or anything up to 3.0 */
static uint32_t gen_weight (hegel_testcase *tc)
{
  switch (hegel_draw_int (tc, 0, 3)) {
  case 0:  return 0;
  case 1:  return 0x10000;
  default: return (uint32_t) hegel_draw_int (tc, 1, 0x30000);
  }
}

static void gen_addr (hegel_testcase *tc, struct m_addr *a, int force_present)
{
  a->present = force_present ? 1 : hegel_draw_bool (tc);
  a->legacy_wire = hegel_draw_bool (tc);
  a->decoy = hegel_draw_bool (tc);
  a->nonce = gen_u32 (tc);
  a->family = hegel_draw_bool (tc) ? AF_INET6 : AF_INET;
  hegel_draw_bytes (tc, 26, 26, a->data, 26);
}

/* ---- addresses on the wire ---- */

static uint32_t m_addr_len (const struct m_addr *a)
{
  return a->family == AF_INET ? 16 : 28;     /* sockaddr_in, sockaddr_in6 */
}

/* entity_addr_t, versioned encoding (marker 1) */
static void enc_addr_versioned (m_buf *b, uint32_t type, uint32_t nonce, uint16_t family,
                                const uint8_t *data, uint32_t addr_len)
{
  mb_u8 (b, 1);                        /* marker */
  mb_u8 (b, 1);                        /* struct_v */
  mb_u8 (b, 1);                        /* struct_compat */
  mb_u32 (b, 4 + 4 + 4 + addr_len);    /* struct_len */
  mb_u32 (b, type);
  mb_u32 (b, nonce);
  mb_u32 (b, addr_len);
  if (addr_len > 0) {
    mb_u16 (b, family);                /* little-endian ss_family */
    mb_raw (b, data, addr_len - 2);
  }
}

/* entity_addr_t, legacy encoding (marker 0): a whole sockaddr_storage */
static void enc_addr_legacy (m_buf *b, uint32_t nonce, uint16_t family, const uint8_t *data)
{
  mb_u8 (b, 0);                        /* marker */
  mb_zero (b, 3);                      /* rest of the type field */
  mb_u32 (b, nonce);
  mb_u8 (b, (uint8_t) (family >> 8));  /* big-endian ss_family */
  mb_u8 (b, (uint8_t) (family & 0xff));
  mb_raw (b, data, 26);
  mb_zero (b, 128 - 2 - 26);
}

/* does the model address go out in the legacy encoding? */
static int m_addr_is_legacy (const struct m_addr *a, int msgr2, int vec)
{
  /* in a vector a legacy-encoded entry decodes as TYPE_LEGACY, which only a
  ** msgr1 client picks */
  return a->legacy_wire && (!vec || !msgr2);
}

/* One OSD address: an addrvec (vec) or a single entity_addr. */
static void enc_osd_addr (m_buf *b, const struct m_addr *a, int msgr2, int vec)
{
  uint32_t my_type = msgr2 ? 2 : 1;
  uint32_t other = msgr2 ? 1 : 2;

  if (vec) {
    mb_u8 (b, 2);                      /* addrvec marker */
    if (!a->present) {
      mb_u32 (b, 0);
      return;
    }
    mb_u32 (b, a->decoy ? 2 : 1);
    if (a->decoy)
      enc_addr_versioned (b, other, ~a->nonce, a->family, a->data, m_addr_len (a));
  } else if (!a->present) {
    enc_addr_versioned (b, 0, 0, 0, a->data, 0);
    return;
  }
  if (m_addr_is_legacy (a, msgr2, vec))
    enc_addr_legacy (b, a->nonce, a->family, a->data);
  else
    enc_addr_versioned (b, my_type, a->nonce, a->family, a->data, m_addr_len (a));
}

/* The struct ceph_entity_addr the decoder must produce for it. */
static void m_addr_image (const struct m_addr *a, int msgr2, int vec, uint8_t img[136])
{
  int      legacy = m_addr_is_legacy (a, msgr2, vec);
  uint32_t type = legacy ? 1 : (msgr2 ? 2 : 1);
  size_t   ndata = legacy ? 26 : m_addr_len (a) - 2;
  int      i;

  memset (img, 0, 136);
  if (!a->present)
    return;
  for (i = 0; i < 4; i++) {
    img[i] = (uint8_t) (type >> (8 * i));
    img[4 + i] = (uint8_t) (a->nonce >> (8 * i));
  }
  img[8] = (uint8_t) (a->family & 0xff);       /* ss_family in host order */
  img[9] = (uint8_t) (a->family >> 8);
  memcpy (img + 10, a->data, ndata);
}

/* ---- CRUSH ---- */

static uint32_t m_tree_nodes (uint32_t size)
{
  uint32_t depth = 1;
  uint32_t t;

  if (size == 0)
    return 0;
  for (t = size - 1; t != 0; t >>= 1)
    depth++;
  return (uint32_t) 1 << depth;
}

/* weight of tree node n: the items whose leaf (node 2j+1) lies under it */
static uint32_t m_tree_node_weight (const struct m_bucket *k, uint32_t n)
{
  uint32_t half, lo, hi, j, sum = 0;

  if (n == 0)
    return 0;
  half = (uint32_t) 1 << __builtin_ctz (n);
  lo = n - half + 1;
  hi = n + half - 1;
  for (j = 0; j < k->size; j++)
    if (2 * j + 1 >= lo && 2 * j + 1 <= hi)
      sum += k->iw[j];
  return sum;
}

static void m_bucket_add (struct m_bucket *k, int32_t item, uint32_t w)
{
  if (k->size >= M_MAX_ITEMS)
    return;
  k->items[k->size] = item;
  k->iw[k->size] = w;
  k->size++;
}

static void m_bucket_finish (struct m_bucket *k, const struct m_opts *o)
{
  uint32_t j;

  if (k->alg == CRUSH_BUCKET_UNIFORM)
    for (j = 1; j < k->size; j++)
      k->iw[j] = k->iw[0];
  k->weight = 0;
  for (j = 0; j < k->size; j++)
    k->weight += k->iw[j];
  if (!o->allow_zero_weight_tree && k->alg == CRUSH_BUCKET_TREE && k->weight == 0 &&
      (k->size & (k->size - 1)) != 0)
    k->alg = CRUSH_BUCKET_STRAW2;
}

static void gen_crush (hegel_testcase *tc, struct m_crush *c, int n_dev, const struct m_opts *o)
{
  int n_host = hegel_draw_int (tc, 1, 3);
  int n_rack = hegel_draw_int (tc, 0, 2);
  int first_rack = 1;
  int first_host = 1 + n_rack;
  int nb = 1 + n_rack + n_host;
  int i, d, t;

  memset (c, 0, sizeof (*c));
  c->max_buckets = nb + hegel_draw_int (tc, 0, 1);    /* maybe an empty slot at the end */
  c->max_devices = n_dev + hegel_draw_int (tc, 0, 2);
  for (t = 0; t < M_N_TYPES; t++)
    gen_name (tc, c->type_name[t]);

  for (i = 0; i < nb; i++) {
    struct m_bucket *k = &c->b[i];

    k->exists = 1;
    k->alg = (uint8_t) hegel_draw_int (tc, CRUSH_BUCKET_UNIFORM, CRUSH_BUCKET_STRAW2);
    k->hash = CRUSH_HASH_RJENKINS1;
    k->type = i == 0 ? M_TYPE_ROOT : (i < first_host ? M_TYPE_RACK : M_TYPE_HOST);
    k->parent = -1;
    k->has_name = 1;
    gen_name (tc, k->name);
  }
  for (d = 0; d < M_OSD_CAP; d++)
    c->dev_parent[d] = -1;

  /* devices into hosts; now and then one stays outside the hierarchy */
  for (d = 0; d < n_dev; d++) {
    int h = first_host + hegel_draw_int (tc, 0, n_host - 1);

    if (c->b[h].size < M_MAX_ITEMS && hegel_draw_int (tc, 0, 7) != 0) {
      m_bucket_add (&c->b[h], d, gen_weight (tc));
      c->dev_parent[d] = h;
    }
  }
  /* hosts into racks (or the root), racks into the root */
  for (i = first_host; i < nb; i++) {
    int par = n_rack > 0 ? first_rack + hegel_draw_int (tc, 0, n_rack - 1) : 0;

    m_bucket_finish (&c->b[i], o);
    m_bucket_add (&c->b[par], -1 - i, c->b[i].weight);
    c->b[i].parent = par;
  }
  for (i = first_rack; i < first_host; i++) {
    m_bucket_finish (&c->b[i], o);
    m_bucket_add (&c->b[0], -1 - i, c->b[i].weight);
    c->b[i].parent = 0;
  }
  m_bucket_finish (&c->b[0], o);

  for (i = 0; i < nb; i++) {
    struct m_bucket *k = &c->b[i];
    uint32_t         j, s;

    if (k->alg == CRUSH_BUCKET_STRAW)
      for (j = 0; j < k->size; j++)
        k->straws[j] = (uint32_t) hegel_draw_int (tc, 0, 0x20000);
    if (k->alg == CRUSH_BUCKET_STRAW2 && k->size > 0) {
      k->ca_ws = (uint32_t) hegel_draw_int (tc, 0, 2);
      for (s = 0; s < k->ca_ws; s++)
        for (j = 0; j < k->size; j++)
          k->ca_w[s][j] = gen_weight (tc);
      k->ca_has_ids = hegel_draw_bool (tc);
      for (j = 0; j < k->size; j++)
        k->ca_id[j] = hegel_draw_bool (tc) ? k->items[j] : hegel_draw_int (tc, -100, 100);
    }
  }

  /* rules: [set_*] take (choose | chooseleaf) [choose | chooseleaf] emit */
  c->max_rules = (uint32_t) hegel_draw_int (tc, 1, M_MAX_RULES);
  for (i = 0; i < (int) c->max_rules; i++) {
    static const uint32_t choose_ops[4] = {
      CRUSH_RULE_CHOOSE_FIRSTN, CRUSH_RULE_CHOOSELEAF_FIRSTN,
      CRUSH_RULE_CHOOSE_INDEP, CRUSH_RULE_CHOOSELEAF_INDEP
    };
    static const int32_t choose_types[5] = { M_TYPE_OSD, M_TYPE_HOST, M_TYPE_RACK, M_TYPE_ROOT, 7 };
    struct m_rule *r = &c->r[i];
    int            n = 0;
    int            n_choose, q;

    r->exists = i == 0 || hegel_draw_int (tc, 0, 4) != 0;
    if (!r->exists)
      continue;
    r->ruleset = (uint8_t) i;
    r->type = hegel_draw_bool (tc) ? CEPH_POOL_TYPE_REP : CEPH_POOL_TYPE_EC;
    r->min_size = 1;
    r->max_size = 10;

    if (hegel_draw_bool (tc)) {
      r->s[n].op = (uint32_t) hegel_draw_int (tc, CRUSH_RULE_SET_CHOOSE_TRIES,
                                              CRUSH_RULE_SET_CHOOSELEAF_STABLE);
      r->s[n].arg1 = hegel_draw_int (tc, 0, 3);
      n++;
    }
    r->s[n].op = CRUSH_RULE_TAKE;
    switch (hegel_draw_int (tc, 0, 5)) {
    case 0:                                           /* some bucket */
      r->s[n].arg1 = -1 - hegel_draw_int (tc, 0, nb - 1);
      break;
    case 1:                                           /* a device, if there is one */
      r->s[n].arg1 = n_dev > 0 ? hegel_draw_int (tc, 0, n_dev - 1) : -1;
      break;
    default:                                          /* the root */
      r->s[n].arg1 = -1;
      break;
    }
    n++;
    n_choose = hegel_draw_int (tc, 1, 2);
    for (q = 0; q < n_choose; q++) {
      r->s[n].op = choose_ops[hegel_draw_int (tc, 0, 3)];
      r->s[n].arg1 = hegel_draw_int (tc, -1, 3);
      r->s[n].arg2 = choose_types[hegel_draw_int (tc, 0, 4)];
      n++;
    }
    r->s[n].op = CRUSH_RULE_EMIT;
    n++;
    r->len = (uint32_t) n;
  }
  c->n_rule_names = hegel_draw_int (tc, 0, 1);

  /* tunables: the decoder's defaults for what the wire does not carry */
  c->tun_level = hegel_draw_int (tc, 0, 7);
  c->choose_local_tries = 2;
  c->choose_local_fallback_tries = 5;
  c->choose_total_tries = 19;
  if (c->tun_level >= 1) {
    c->choose_local_tries = (uint32_t) hegel_draw_int (tc, 0, 3);
    c->choose_local_fallback_tries = (uint32_t) hegel_draw_int (tc, 0, 5);
    c->choose_total_tries = (uint32_t) hegel_draw_int (tc, 0, 30);
  }
  if (c->tun_level >= 2)
    c->chooseleaf_descend_once = (uint32_t) hegel_draw_int (tc, 0, 1);
  if (c->tun_level >= 3)
    c->chooseleaf_vary_r = (uint8_t) hegel_draw_int (tc, 0, 2);
  if (c->tun_level >= 5)
    c->chooseleaf_stable = (uint8_t) hegel_draw_int (tc, 0, 1);
  c->n_class = hegel_draw_int (tc, 0, 2);
  c->ca_index = hegel_draw_bool (tc) ? -1 : hegel_draw_int (tc, 0, 6);
}

static int m_bucket_has_choose_arg (const struct m_bucket *k)
{
  return k->exists && (k->ca_ws > 0 || k->ca_has_ids);
}

static void enc_crush (m_buf *b, const struct m_crush *c)
{
  uint32_t n_names = 0, n_args = 0;
  int      i, t;
  uint32_t j, s;

  mb_u32 (b, (uint32_t) CRUSH_MAGIC);
  mb_u32 (b, (uint32_t) c->max_buckets);
  mb_u32 (b, c->max_rules);
  mb_u32 (b, (uint32_t) c->max_devices);

  for (i = 0; i < c->max_buckets; i++) {
    const struct m_bucket *k = &c->b[i];
    uint32_t               sum = 0, nn;

    if (!k->exists) {
      mb_u32 (b, 0);
      continue;
    }
    mb_u32 (b, k->alg);
    mb_u32 (b, (uint32_t) (-1 - i));
    mb_u16 (b, k->type);
    mb_u8 (b, k->alg);
    mb_u8 (b, k->hash);
    mb_u32 (b, k->weight);
    mb_u32 (b, k->size);
    for (j = 0; j < k->size; j++)
      mb_u32 (b, (uint32_t) k->items[j]);
    switch (k->alg) {
    case CRUSH_BUCKET_UNIFORM:
      mb_u32 (b, k->iw[0]);
      break;
    case CRUSH_BUCKET_LIST:
      for (j = 0; j < k->size; j++) {
        sum += k->iw[j];
        mb_u32 (b, k->iw[j]);
        mb_u32 (b, sum);
      }
      break;
    case CRUSH_BUCKET_TREE:
      nn = m_tree_nodes (k->size);
      mb_u8 (b, (uint8_t) nn);
      for (j = 0; j < nn; j++)
        mb_u32 (b, m_tree_node_weight (k, j));
      break;
    case CRUSH_BUCKET_STRAW:
      for (j = 0; j < k->size; j++) {
        mb_u32 (b, k->iw[j]);
        mb_u32 (b, k->straws[j]);
      }
      break;
    default:                                          /* straw2 */
      for (j = 0; j < k->size; j++)
        mb_u32 (b, k->iw[j]);
      break;
    }
  }

  for (i = 0; i < (int) c->max_rules; i++) {
    const struct m_rule *r = &c->r[i];

    if (!r->exists) {
      mb_u32 (b, 0);
      continue;
    }
    mb_u32 (b, 1);
    mb_u32 (b, r->len);
    mb_u8 (b, r->ruleset);
    mb_u8 (b, r->type);
    mb_u8 (b, r->min_size);
    mb_u8 (b, r->max_size);
    for (j = 0; j < r->len; j++) {
      mb_u32 (b, r->s[j].op);
      mb_u32 (b, (uint32_t) r->s[j].arg1);
      mb_u32 (b, (uint32_t) r->s[j].arg2);
    }
  }

  /* type_map, name_map, rule_name_map */
  mb_u32 (b, M_N_TYPES);
  for (t = 0; t < M_N_TYPES; t++) {
    mb_u32 (b, m_type_ids[t]);
    mb_str (b, c->type_name[t]);
  }
  for (i = 0; i < c->max_buckets; i++)
    if (c->b[i].exists && c->b[i].has_name)
      n_names++;
  mb_u32 (b, n_names);
  for (i = 0; i < c->max_buckets; i++)
    if (c->b[i].exists && c->b[i].has_name) {
      mb_u32 (b, (uint32_t) (-1 - i));
      mb_str (b, c->b[i].name);
    }
  mb_u32 (b, (uint32_t) c->n_rule_names);
  for (i = 0; i < c->n_rule_names; i++) {
    mb_u32 (b, (uint32_t) i);
    mb_str (b, "rule");
  }

  /* the optional tail */
  if (c->tun_level >= 1) {
    mb_u32 (b, c->choose_local_tries);
    mb_u32 (b, c->choose_local_fallback_tries);
    mb_u32 (b, c->choose_total_tries);
  }
  if (c->tun_level >= 2)
    mb_u32 (b, c->chooseleaf_descend_once);
  if (c->tun_level >= 3)
    mb_u8 (b, c->chooseleaf_vary_r);
  if (c->tun_level >= 4) {
    mb_u8 (b, 1);                                     /* straw_calc_version */
    mb_u32 (b, 0x36);                                 /* allowed_bucket_algs */
  }
  if (c->tun_level >= 5)
    mb_u8 (b, c->chooseleaf_stable);
  if (c->tun_level >= 6) {
    mb_u32 (b, (uint32_t) c->n_class);                /* class_map: device -> class */
    for (i = 0; i < c->n_class; i++) {
      mb_u32 (b, (uint32_t) i);
      mb_u32 (b, 0);
    }
    mb_u32 (b, c->n_class > 0 ? 1 : 0);               /* class_name */
    if (c->n_class > 0) {
      mb_u32 (b, 0);
      mb_str (b, "hdd");
    }
    mb_u32 (b, c->n_class > 0 ? 1 : 0);               /* class_bucket: bucket -> (class -> shadow) */
    if (c->n_class > 0) {
      mb_u32 (b, (uint32_t) -1);
      mb_u32 (b, 1);
      mb_u32 (b, 0);
      mb_u32 (b, (uint32_t) -100);
    }
  }
  if (c->tun_level >= 7) {
    for (i = 0; i < c->max_buckets; i++)
      if (m_bucket_has_choose_arg (&c->b[i]))
        n_args++;
    mb_u32 (b, 1);                                    /* one choose_arg_map */
    mb_u64 (b, (uint64_t) c->ca_index);
    mb_u32 (b, n_args);
    for (i = 0; i < c->max_buckets; i++) {
      const struct m_bucket *k = &c->b[i];

      if (!m_bucket_has_choose_arg (k))
        continue;
      mb_u32 (b, (uint32_t) i);
      mb_u32 (b, k->ca_ws);
      for (s = 0; s < k->ca_ws; s++) {
        mb_u32 (b, k->size);
        for (j = 0; j < k->size; j++)
          mb_u32 (b, k->ca_w[s][j]);
      }
      mb_u32 (b, k->ca_has_ids ? k->size : 0);
      if (k->ca_has_ids)
        for (j = 0; j < k->size; j++)
          mb_u32 (b, (uint32_t) k->ca_id[j]);
    }
  }
}

static void check_crush (struct crush_map *k, const struct m_crush *c)
{
  int      i, t;
  uint32_t j, s;

  HEGEL_ASSERT (k->max_buckets == c->max_buckets && k->max_rules == c->max_rules &&
                k->max_devices == c->max_devices,
                "crush header: decoded %d/%u/%d, encoded %d/%u/%d",
                k->max_buckets, k->max_rules, k->max_devices,
                c->max_buckets, c->max_rules, c->max_devices);

  for (i = 0; i < c->max_buckets; i++) {
    struct crush_bucket   *kb = k->buckets[i];
    const struct m_bucket *mb = &c->b[i];
    uint32_t               sum = 0;

    HEGEL_ASSERT ((kb != NULL) == (mb->exists != 0), "bucket %d: decoded %s, encoded %s", i,
                  kb ? "present" : "absent", mb->exists ? "present" : "absent");
    if (kb == NULL)
      continue;
    HEGEL_ASSERT (kb->id == -1 - i && kb->type == mb->type && kb->alg == mb->alg &&
                  kb->hash == mb->hash && kb->weight == mb->weight && kb->size == mb->size,
                  "bucket %d header: id %d type %u alg %u hash %u weight %u size %u, "
                  "encoded type %u alg %u hash %u weight %u size %u", i, kb->id,
                  (unsigned) kb->type, (unsigned) kb->alg, (unsigned) kb->hash, kb->weight, kb->size,
                  (unsigned) mb->type, (unsigned) mb->alg, (unsigned) mb->hash, mb->weight, mb->size);
    for (j = 0; j < mb->size; j++)
      HEGEL_ASSERT (kb->items[j] == mb->items[j], "bucket %d item %u: %d, encoded %d", i, j,
                    kb->items[j], mb->items[j]);
    switch (mb->alg) {
    case CRUSH_BUCKET_UNIFORM:
      HEGEL_ASSERT (((struct crush_bucket_uniform *) kb)->item_weight == mb->iw[0],
                    "uniform bucket %d: item_weight %u, encoded %u", i,
                    ((struct crush_bucket_uniform *) kb)->item_weight, mb->iw[0]);
      break;
    case CRUSH_BUCKET_LIST:
      for (j = 0; j < mb->size; j++) {
        struct crush_bucket_list *l = (struct crush_bucket_list *) kb;

        sum += mb->iw[j];
        HEGEL_ASSERT (l->item_weights[j] == mb->iw[j] && l->sum_weights[j] == sum,
                      "list bucket %d item %u: weights %u/%u, encoded %u/%u", i, j,
                      l->item_weights[j], l->sum_weights[j], mb->iw[j], sum);
      }
      break;
    case CRUSH_BUCKET_TREE: {
      struct crush_bucket_tree *tr = (struct crush_bucket_tree *) kb;
      uint32_t                  nn = m_tree_nodes (mb->size);

      HEGEL_ASSERT (tr->num_nodes == nn, "tree bucket %d: num_nodes %u, encoded %u", i,
                    (unsigned) tr->num_nodes, nn);
      for (j = 0; j < nn; j++)
        HEGEL_ASSERT (tr->node_weights[j] == m_tree_node_weight (mb, j),
                      "tree bucket %d node %u: weight %u, encoded %u", i, j, tr->node_weights[j],
                      m_tree_node_weight (mb, j));
      break;
    }
    case CRUSH_BUCKET_STRAW:
      for (j = 0; j < mb->size; j++) {
        struct crush_bucket_straw *st = (struct crush_bucket_straw *) kb;

        HEGEL_ASSERT (st->item_weights[j] == mb->iw[j] && st->straws[j] == mb->straws[j],
                      "straw bucket %d item %u: %u/%u, encoded %u/%u", i, j, st->item_weights[j],
                      st->straws[j], mb->iw[j], mb->straws[j]);
      }
      break;
    default:
      for (j = 0; j < mb->size; j++) {
        struct crush_bucket_straw2 *st = (struct crush_bucket_straw2 *) kb;

        HEGEL_ASSERT (st->item_weights[j] == mb->iw[j], "straw2 bucket %d item %u: %u, encoded %u",
                      i, j, st->item_weights[j], mb->iw[j]);
      }
      break;
    }
    if (mb->has_name) {
      struct crush_name_node *cn = lookup_crush_name (&k->names, -1 - i);

      HEGEL_ASSERT (cn != NULL && strcmp (cn->cn_name, mb->name) == 0,
                    "bucket %d name: decoded '%s', encoded '%s'", i, cn ? cn->cn_name : "(none)",
                    mb->name);
    }
  }

  for (i = 0; i < (int) c->max_rules; i++) {
    struct crush_rule   *kr = k->rules[i];
    const struct m_rule *mr = &c->r[i];

    HEGEL_ASSERT ((kr != NULL) == (mr->exists != 0), "rule %d: decoded %s, encoded %s", i,
                  kr ? "present" : "absent", mr->exists ? "present" : "absent");
    if (kr == NULL)
      continue;
    HEGEL_ASSERT (kr->len == mr->len && kr->mask.ruleset == mr->ruleset &&
                  kr->mask.type == mr->type && kr->mask.min_size == mr->min_size &&
                  kr->mask.max_size == mr->max_size,
                  "rule %d header: len %u mask %u/%u/%u/%u, encoded len %u mask %u/%u/%u/%u", i,
                  kr->len, (unsigned) kr->mask.ruleset, (unsigned) kr->mask.type,
                  (unsigned) kr->mask.min_size, (unsigned) kr->mask.max_size, mr->len,
                  (unsigned) mr->ruleset, (unsigned) mr->type, (unsigned) mr->min_size,
                  (unsigned) mr->max_size);
    for (j = 0; j < mr->len; j++)
      HEGEL_ASSERT (kr->steps[j].op == mr->s[j].op && kr->steps[j].arg1 == mr->s[j].arg1 &&
                    kr->steps[j].arg2 == mr->s[j].arg2,
                    "rule %d step %u: %u(%d, %d), encoded %u(%d, %d)", i, j, kr->steps[j].op,
                    kr->steps[j].arg1, kr->steps[j].arg2, mr->s[j].op, mr->s[j].arg1,
                    mr->s[j].arg2);
  }

  for (t = 0; t < M_N_TYPES; t++) {
    struct crush_name_node *cn = lookup_crush_name (&k->type_names, m_type_ids[t]);

    HEGEL_ASSERT (cn != NULL && strcmp (cn->cn_name, c->type_name[t]) == 0,
                  "type %u name: decoded '%s', encoded '%s'", (unsigned) m_type_ids[t],
                  cn ? cn->cn_name : "(none)", c->type_name[t]);
  }

  HEGEL_ASSERT (k->choose_local_tries == c->choose_local_tries &&
                k->choose_local_fallback_tries == c->choose_local_fallback_tries &&
                k->choose_total_tries == c->choose_total_tries &&
                k->chooseleaf_descend_once == c->chooseleaf_descend_once &&
                k->chooseleaf_vary_r == c->chooseleaf_vary_r &&
                k->chooseleaf_stable == c->chooseleaf_stable,
                "tunables (tail level %d): decoded %u/%u/%u/%u/%u/%u, expected %u/%u/%u/%u/%u/%u",
                c->tun_level, k->choose_local_tries, k->choose_local_fallback_tries,
                k->choose_total_tries, k->chooseleaf_descend_once,
                (unsigned) k->chooseleaf_vary_r, (unsigned) k->chooseleaf_stable,
                c->choose_local_tries, c->choose_local_fallback_tries, c->choose_total_tries,
                c->chooseleaf_descend_once, (unsigned) c->chooseleaf_vary_r,
                (unsigned) c->chooseleaf_stable);

  if (c->tun_level >= 7) {
    struct crush_choose_arg_map *am = lookup_choose_arg_map (&k->choose_args, c->ca_index);

    HEGEL_ASSERT (am != NULL && am->size == (uint32_t) c->max_buckets,
                  "choose_args map %lld: %s", (long long) c->ca_index,
                  am ? "wrong size" : "not decoded");
    for (i = 0; i < c->max_buckets; i++) {
      const struct m_bucket   *mb = &c->b[i];
      struct crush_choose_arg *a = &am->args[i];
      uint32_t                 ws = m_bucket_has_choose_arg (mb) ? mb->ca_ws : 0;
      uint32_t                 ids = m_bucket_has_choose_arg (mb) && mb->ca_has_ids ? mb->size : 0;

      HEGEL_ASSERT (a->weight_set_size == ws && a->ids_size == ids,
                    "choose_arg of bucket %d: %u weight sets, %u ids; encoded %u, %u", i,
                    a->weight_set_size, a->ids_size, ws, ids);
      for (s = 0; s < ws; s++) {
        HEGEL_ASSERT (a->weight_set[s].size == mb->size, "choose_arg %d weight set %u: size %u", i,
                      s, a->weight_set[s].size);
        for (j = 0; j < mb->size; j++)
          HEGEL_ASSERT (a->weight_set[s].weights[j] == mb->ca_w[s][j],
                        "choose_arg %d weight set %u item %u: %u, encoded %u", i, s, j,
                        a->weight_set[s].weights[j], mb->ca_w[s][j]);
      }
      for (j = 0; j < ids; j++)
        HEGEL_ASSERT (a->ids[j] == mb->ca_id[j], "choose_arg %d id %u: %d, encoded %d", i, j,
                      a->ids[j], mb->ca_id[j]);
    }
  } else {
    HEGEL_ASSERT (RB_EMPTY_ROOT (&k->choose_args), "choose_args decoded but none was encoded");
  }
}

/* ---- pools ---- */

static const uint32_t m_pg_num_edges[] = { 1, 2, 3, 4, 5, 7, 8, 9, 255, 256, 257, 4096, 65535, 65536 };

static void gen_pool (hegel_testcase *tc, struct m_pool *p, int64_t id, const struct m_crush *c,
                      const struct m_opts *o)
{
  int      rule = hegel_draw_int (tc, 0, (int) c->max_rules - 1);
  uint32_t max_pg = o->max_pg_num > 0 ? (uint32_t) o->max_pg_num : 65536;

  memset (p, 0, sizeof (*p));
  p->id = id;
  p->ev = (uint8_t) hegel_draw_int (tc, 5, 29);
  p->crush_ruleset = (uint8_t) rule;
  if (c->r[rule].exists && hegel_draw_int (tc, 0, 7) != 0)
    p->type = c->r[rule].type;
  else
    p->type = hegel_draw_bool (tc) ? CEPH_POOL_TYPE_REP : CEPH_POOL_TYPE_EC;
  p->size = (uint8_t) hegel_draw_int (tc, 1, 6);
  p->min_size = p->ev >= 7 ? (uint8_t) hegel_draw_int (tc, 0, p->size)
                           : (uint8_t) (p->size - p->size / 2);
  p->object_hash = hegel_draw_bool (tc) ? CEPH_STR_HASH_RJENKINS : CEPH_STR_HASH_LINUX;
  if (hegel_draw_bool (tc)) {
    p->pg_num = m_pg_num_edges[hegel_draw_int (tc, 0, 13)];
    if (p->pg_num > max_pg)
      p->pg_num = max_pg;
  } else {
    p->pg_num = (uint32_t) hegel_draw_int (tc, 1, max_pg < 300 ? (int) max_pg : 300);
  }
  p->pgp_num = hegel_draw_bool (tc) ? p->pg_num : (uint32_t) hegel_draw_int (tc, 1, (int) p->pg_num);
  p->flags = hegel_draw_bool (tc) ? CEPH_POOL_FLAG_HASHPSPOOL : 0;
  p->flags |= (uint64_t) hegel_draw_int (tc, 0, 0xfff) << 1;
  p->read_tier = -1;
  p->write_tier = -1;
  if (p->ev >= 9) {
    if (hegel_draw_bool (tc))
      p->read_tier = hegel_draw_int (tc, 0, 5);
    if (hegel_draw_bool (tc))
      p->write_tier = hegel_draw_int (tc, 0, 5);
  }
  p->lfrr = p->ev >= 15 ? gen_u32 (tc) : 0;
  p->lfrr_old = gen_u32 (tc);
  p->n_snaps = hegel_draw_int (tc, 0, 2);
  p->n_removed = hegel_draw_int (tc, 0, 2);
  p->n_tiers = hegel_draw_int (tc, 0, 2);
  p->n_props = hegel_draw_int (tc, 0, 2);
  p->pad = hegel_draw_int (tc, 0, 5);
}

/* pg_pool_t: ev, cv, length, then the fields each version added */
static void enc_pool (m_buf *b, const struct m_pool *p)
{
  size_t len_at, start;
  int    i;

  mb_u8 (b, p->ev);
  mb_u8 (b, 5);                          /* compat */
  len_at = mb_hole32 (b);
  start = b->len;

  mb_u8 (b, p->type);
  mb_u8 (b, p->size);
  mb_u8 (b, p->crush_ruleset);
  mb_u8 (b, p->object_hash);
  mb_u32 (b, p->pg_num);
  mb_u32 (b, p->pgp_num);
  mb_zero (b, 4 + 4 + 4 + 8 + 4);        /* lpg_num, lpgp_num, last_change, snap_seq, snap_epoch */
  mb_u32 (b, (uint32_t) p->n_snaps);     /* snaps: snapid -> pool_snap_info_t */
  for (i = 0; i < p->n_snaps; i++) {
    mb_u64 (b, (uint64_t) i + 1);
    mb_u8 (b, 2);
    mb_u8 (b, 2);
    mb_u32 (b, 8 + 8 + 4);               /* its length, then snapid, stamp, empty name */
    mb_zero (b, 8 + 8 + 4);
  }
  mb_u32 (b, (uint32_t) p->n_removed);   /* removed_snaps: interval_set<snapid> */
  for (i = 0; i < p->n_removed; i++) {
    mb_u64 (b, (uint64_t) i * 10);
    mb_u64 (b, 3);
  }
  mb_u64 (b, 0);                         /* auid */
  mb_u64 (b, p->flags);
  mb_u32 (b, 0);                         /* crash_replay_interval */
  if (p->ev >= 7)
    mb_u8 (b, p->min_size);
  if (p->ev >= 8)
    mb_zero (b, 8 + 8);                  /* quota_max_bytes, quota_max_objects */
  if (p->ev >= 9) {
    mb_u32 (b, (uint32_t) p->n_tiers);
    for (i = 0; i < p->n_tiers; i++)
      mb_u64 (b, (uint64_t) i + 20);
    mb_u64 (b, (uint64_t) -1);           /* tier_of */
    mb_u8 (b, 0);                        /* cache_mode */
    mb_u64 (b, (uint64_t) p->read_tier);
    mb_u64 (b, (uint64_t) p->write_tier);
  }
  if (p->ev >= 10) {
    mb_u32 (b, (uint32_t) p->n_props);
    for (i = 0; i < p->n_props; i++) {
      mb_str (b, "key");
      mb_str (b, "value");
    }
  }
  if (p->ev >= 11) {
    mb_u8 (b, 1);                        /* hit_set_params: v, cv, length, body */
    mb_u8 (b, 1);
    mb_u32 (b, 1);
    mb_u8 (b, 0);
    mb_zero (b, 4 + 4);                  /* hit_set_period, hit_set_count */
  }
  if (p->ev >= 12)
    mb_u32 (b, 4096);                    /* stripe_width */
  if (p->ev >= 13)
    mb_zero (b, 16 + 8 + 8);             /* target_max_*, cache_target_*, cache_min_* */
  if (p->ev >= 14)
    mb_str (b, "profile");               /* erasure_code_profile */
  if (p->ev >= 15)
    mb_u32 (b, p->ev >= 25 ? p->lfrr_old : p->lfrr);
  if (p->ev >= 16)
    mb_u32 (b, 0);                       /* min_read_recency_for_promote */
  if (p->ev >= 17)
    mb_u64 (b, 0);                       /* expected_num_objects */
  if (p->ev >= 19)
    mb_u32 (b, 0);                       /* cache_target_dirty_high_ratio_micro */
  if (p->ev >= 20)
    mb_u32 (b, 0);                       /* min_write_recency_for_promote */
  if (p->ev >= 21)
    mb_u8 (b, 1);                        /* use_gmt_hitset */
  if (p->ev >= 22)
    mb_u8 (b, 0);                        /* fast_read */
  if (p->ev >= 23)
    mb_zero (b, 4 + 4);                  /* hit_set_grade_decay_rate, hit_set_search_last_n */
  if (p->ev >= 24) {
    mb_u8 (b, 1);                        /* opts: v, cv, length, body */
    mb_u8 (b, 1);
    mb_u32 (b, 4);
    mb_zero (b, 4);
  }
  if (p->ev >= 25)
    mb_u32 (b, p->lfrr);
  mb_zero (b, (size_t) p->pad);          /* what newer versions append: ignored */

  mb_fill32 (b, len_at, (uint32_t) (b->len - start));
}

/* "the smallest 2^n-1 that is >= pg_num - 1", by doubling */
static int m_pg_mask (uint32_t pg_num)
{
  uint32_t mask = 0;

  while (mask < pg_num - 1)
    mask = mask * 2 + 1;
  return (int) mask;
}

static int m_pool_find (const struct m_map *m, int64_t id)
{
  int i;

  for (i = 0; i < m->n_pools; i++)
    if (m->pools[i].id == id)
      return i;
  return -1;
}

/* ---- per-PG mappings ---- */

static void enc_pgid (m_buf *b, uint64_t pool, uint32_t seed)
{
  mb_u8 (b, 1);                          /* version */
  mb_u64 (b, pool);
  mb_u32 (b, seed);
  mb_u32 (b, (uint32_t) -1);             /* preferred: deprecated */
}

static void enc_pgm (m_buf *b, const struct m_pgm *e, int kind)
{
  int i;

  enc_pgid (b, e->pool, e->seed);
  switch (kind) {
  case M_PRIMARY_TEMP:
    mb_u32 (b, (uint32_t) e->v[0]);
    break;
  case M_PG_UPMAP_ITEMS:
    mb_u32 (b, (uint32_t) e->len);
    for (i = 0; i < 2 * e->len; i++)
      mb_u32 (b, (uint32_t) e->v[i]);
    break;
  default:
    mb_u32 (b, (uint32_t) e->len);
    for (i = 0; i < e->len; i++)
      mb_u32 (b, (uint32_t) e->v[i]);
    break;
  }
}

static void enc_pgms (m_buf *b, const struct m_pgm *l, int n, int kind)
{
  int i;

  mb_u32 (b, (uint32_t) n);
  for (i = 0; i < n; i++)
    enc_pgm (b, &l[i], kind);
}

static int m_pgm_find (const struct m_pgm *l, int n, uint64_t pool, uint32_t seed)
{
  int i;

  for (i = 0; i < n; i++)
    if (l[i].pool == pool && l[i].seed == seed)
      return i;
  return -1;
}

static void m_pgm_del (struct m_pgm *l, int *n, uint64_t pool, uint32_t seed)
{
  int i = m_pgm_find (l, *n, pool, seed);

  if (i >= 0) {
    l[i] = l[*n - 1];
    (*n)--;
  }
}

/* replace-or-add; the caller made sure there is room */
static void m_pgm_put (struct m_pgm *l, int *n, const struct m_pgm *e)
{
  m_pgm_del (l, n, e->pool, e->seed);
  if (*n < M_PGM_CAP) {
    l[*n] = *e;
    (*n)++;
  }
}

/* the payload of one entry: OSDs below max_osd (max_osd > 0) */
static void gen_pgm_payload (hegel_testcase *tc, struct m_pgm *e, int kind, uint32_t max_osd,
                             int min_len)
{
  int i;

  e->len = hegel_draw_int (tc, min_len, M_PGM_LEN);
  for (i = 0; i < 2 * M_PGM_LEN; i++)
    e->v[i] = 0;
  if (kind == M_PRIMARY_TEMP) {
    e->len = 0;
    e->v[0] = hegel_draw_int (tc, 0, (int) max_osd - 1);
    return;
  }
  for (i = 0; i < (kind == M_PG_UPMAP_ITEMS ? 2 : 1) * e->len; i++)
    e->v[i] = hegel_draw_int (tc, 0, (int) max_osd - 1);
}

/* entries for PGs of existing pools, each PG at most once */
static void gen_pgms (hegel_testcase *tc, const struct m_map *m, struct m_pgm *l, int *n, int kind)
{
  int want, i;

  *n = 0;
  if (m->n_pools == 0 || m->max_osd == 0)
    return;
  want = hegel_draw_int (tc, 0, M_MAX_PGM);
  for (i = 0; i < want; i++) {
    const struct m_pool *p = &m->pools[hegel_draw_int (tc, 0, m->n_pools - 1)];
    struct m_pgm         e;

    e.pool = (uint64_t) p->id;
    e.seed = (uint32_t) hegel_draw_int (tc, 0, p->pg_num > 8 ? 7 : (int) p->pg_num - 1);
    gen_pgm_payload (tc, &e, kind, m->max_osd, 1);
    if (m_pgm_find (l, *n, e.pool, e.seed) < 0) {
      l[*n] = e;
      (*n)++;
    }
  }
}

/* ---- the full map ---- */

static void gen_map (hegel_testcase *tc, struct m_map *m, const struct m_opts *o)
{
  int64_t  id = 0;
  uint32_t i;
  int      k;

  memset (m, 0, sizeof (*m));
  m->client_v = (uint8_t) hegel_draw_int (tc, o->min_client_v, 9);
  m->old_header = m->client_v == 0 && hegel_draw_bool (tc);
  m->msgr2 = hegel_draw_bool (tc);
  hegel_draw_bytes (tc, 16, 16, m->fsid, 16);
  m->epoch = (uint32_t) hegel_draw_int (tc, 1, 100000);
  hegel_draw_bytes (tc, 8, 8, m->created, 8);
  hegel_draw_bytes (tc, 8, 8, m->modified, 8);
  m->flags = gen_u32 (tc);

  m->max_osd = (uint32_t) hegel_draw_int (tc, o->min_osd, M_MAX_OSD);
  m->wire_aff = m->client_v >= 2 && m->max_osd > 0 && hegel_draw_bool (tc);
  for (i = 0; i < M_OSD_CAP; i++)
    m->aff[i] = CEPH_OSD_DEFAULT_PRIMARY_AFFINITY;
  for (i = 0; i < m->max_osd; i++) {
    /* EXISTS, UP, AUTOOUT, NEW; versions that carry 32-bit states may set more */
    m->state[i] = (uint32_t) hegel_draw_int (tc, 0, 15);
    if (m->client_v >= 5 && hegel_draw_int (tc, 0, 7) == 0)
      m->state[i] |= 0x100;
    m->weight[i] = hegel_draw_int (tc, 0, 3) == 0 ? (uint32_t) hegel_draw_int (tc, 0, 0x10000)
                                                  : 0x10000;
    gen_addr (tc, &m->addr[i], 0);
    m_addr_image (&m->addr[i], m->msgr2, m->client_v >= 8, m->addr_img[i]);
    if (m->wire_aff)
      m->aff[i] = hegel_draw_bool (tc) ? CEPH_OSD_DEFAULT_PRIMARY_AFFINITY
                                       : (uint32_t) hegel_draw_int (tc, 0, 0x10000);
  }

  gen_crush (tc, &m->crush, (int) m->max_osd, o);

  m->n_pools = hegel_draw_int (tc, o->min_pools, M_MAX_POOLS);
  for (k = 0; k < m->n_pools; k++) {
    id += hegel_draw_int (tc, k == 0 ? 0 : 1, 3);
    gen_pool (tc, &m->pools[k], id, &m->crush, o);
    m->pools[k].has_name = hegel_draw_bool (tc);
    if (m->pools[k].has_name)
      gen_name (tc, m->pools[k].name);
  }
  m->pool_max = (uint32_t) id + (uint32_t) hegel_draw_int (tc, 0, 2);

  gen_pgms (tc, m, m->pg_temp, &m->n_pg_temp, M_PG_TEMP);
  if (m->client_v >= 1 && o->primary_temp) {
    /* "shouldn't ever be a nonexistent or down OSD" (osdmap.c, get_temp_osds) */
    gen_pgms (tc, m, m->primary_temp, &m->n_primary_temp, M_PRIMARY_TEMP);
    for (k = 0; k < m->n_primary_temp; k++) {
      uint32_t osd = (uint32_t) m->primary_temp[k].v[0];
      uint32_t up = CEPH_OSD_EXISTS | CEPH_OSD_UP;

      if ((m->state[osd] & up) != up) {
        m->primary_temp[k] = m->primary_temp[m->n_primary_temp - 1];
        m->n_primary_temp--;
        k--;
      }
    }
  }
  if (m->client_v >= 4) {
    gen_pgms (tc, m, m->pg_upmap, &m->n_pg_upmap, M_PG_UPMAP);
    gen_pgms (tc, m, m->pg_upmap_items, &m->n_pg_upmap_items, M_PG_UPMAP_ITEMS);
  }
  m->n_ec_profiles = hegel_draw_int (tc, 0, 1);
  m->pad = hegel_draw_int (tc, 0, 4);
}

/* the versioned header of a full map or an incremental */
static void enc_header (m_buf *b, uint8_t client_v, int old_header)
{
  if (old_header) {
    mb_u16 (b, 6);                       /* pre-v7 encoding: one 16-bit version */
    return;
  }
  mb_u8 (b, 8);                          /* wrapper struct_v (>= 7) */
  mb_u8 (b, 7);                          /* wrapper compat */
  mb_u32 (b, 0);                         /* wrapper length: ignored */
  mb_u8 (b, client_v);                   /* client-data struct_v */
  mb_u8 (b, 1);                          /* client-data compat */
  mb_u32 (b, 0);                         /* client-data length: ignored */
}

static void enc_ec_profiles (m_buf *b, int n)
{
  int i;

  mb_u32 (b, (uint32_t) n);
  for (i = 0; i < n; i++) {
    mb_str (b, "default");
    mb_u32 (b, 2);
    mb_str (b, "k");
    mb_str (b, "2");
    mb_str (b, "m");
    mb_str (b, "1");
  }
}

static void enc_full (m_buf *b, const struct m_map *m)
{
  uint32_t i, n_names = 0;
  size_t   len_at, start;
  int      k;

  enc_header (b, m->client_v, m->old_header);
  mb_raw (b, m->fsid, 16);
  mb_u32 (b, m->epoch);
  mb_raw (b, m->created, 8);
  mb_raw (b, m->modified, 8);

  mb_u32 (b, (uint32_t) m->n_pools);
  for (k = 0; k < m->n_pools; k++) {
    mb_u64 (b, (uint64_t) m->pools[k].id);
    enc_pool (b, &m->pools[k]);
  }
  for (k = 0; k < m->n_pools; k++)
    if (m->pools[k].has_name)
      n_names++;
  mb_u32 (b, n_names);
  for (k = 0; k < m->n_pools; k++)
    if (m->pools[k].has_name) {
      mb_u64 (b, (uint64_t) m->pools[k].id);
      mb_str (b, m->pools[k].name);
    }
  mb_u32 (b, m->pool_max);
  mb_u32 (b, m->flags);
  mb_u32 (b, m->max_osd);

  mb_u32 (b, m->max_osd);                /* osd_state */
  for (i = 0; i < m->max_osd; i++) {
    if (m->client_v >= 5)
      mb_u32 (b, m->state[i]);
    else
      mb_u8 (b, (uint8_t) m->state[i]);
  }
  mb_u32 (b, m->max_osd);                /* osd_weight */
  for (i = 0; i < m->max_osd; i++)
    mb_u32 (b, m->weight[i]);
  mb_u32 (b, m->max_osd);                /* osd_addrs->client_addrs */
  for (i = 0; i < m->max_osd; i++)
    enc_osd_addr (b, &m->addr[i], m->msgr2, m->client_v >= 8);

  enc_pgms (b, m->pg_temp, m->n_pg_temp, M_PG_TEMP);
  if (m->client_v >= 1)
    enc_pgms (b, m->primary_temp, m->n_primary_temp, M_PRIMARY_TEMP);
  if (m->client_v >= 2) {
    mb_u32 (b, m->wire_aff ? m->max_osd : 0);
    if (m->wire_aff)
      for (i = 0; i < m->max_osd; i++)
        mb_u32 (b, m->aff[i]);
  }

  len_at = mb_hole32 (b);                /* crush */
  start = b->len;
  enc_crush (b, &m->crush);
  mb_fill32 (b, len_at, (uint32_t) (b->len - start));

  if (m->client_v >= 3)
    enc_ec_profiles (b, m->n_ec_profiles);
  if (m->client_v >= 4) {
    enc_pgms (b, m->pg_upmap, m->n_pg_upmap, M_PG_UPMAP);
    enc_pgms (b, m->pg_upmap_items, m->n_pg_upmap_items, M_PG_UPMAP_ITEMS);
  }
  mb_zero (b, (size_t) m->pad);          /* later sections: ignored */
}

/* ---- comparing a decoded map with the model ---- */

static int t_rb_count (struct rb_root *root)
{
  struct rb_node *n;
  int             count = 0;

  for (n = rb_first (root); n != NULL; n = rb_next (n))
    count++;
  return count;
}

static void check_pgms (struct rb_root *root, const struct m_pgm *l, int n, int kind,
                        const char *what)
{
  int i, j;

  HEGEL_ASSERT (t_rb_count (root) == n, "%s: %d entries decoded, %d in the model", what,
                t_rb_count (root), n);
  for (i = 0; i < n; i++) {
    struct ceph_pg          pgid;
    struct ceph_pg_mapping *pg;

    pgid.pool = l[i].pool;
    pgid.seed = l[i].seed;
    pg = lookup_pg_mapping (root, &pgid);
    HEGEL_ASSERT (pg != NULL, "%s: no entry for pg %llu.%x", what, (unsigned long long) l[i].pool,
                  l[i].seed);
    switch (kind) {
    case M_PRIMARY_TEMP:
      HEGEL_ASSERT (pg->primary_temp.osd == l[i].v[0], "%s %llu.%x: osd %d, model %d", what,
                    (unsigned long long) l[i].pool, l[i].seed, pg->primary_temp.osd, l[i].v[0]);
      break;
    case M_PG_UPMAP_ITEMS:
      HEGEL_ASSERT (pg->pg_upmap_items.len == l[i].len, "%s %llu.%x: len %d, model %d", what,
                    (unsigned long long) l[i].pool, l[i].seed, pg->pg_upmap_items.len, l[i].len);
      for (j = 0; j < l[i].len; j++)
        HEGEL_ASSERT (pg->pg_upmap_items.from_to[j][0] == l[i].v[2 * j] &&
                      pg->pg_upmap_items.from_to[j][1] == l[i].v[2 * j + 1],
                      "%s %llu.%x pair %d: %d->%d, model %d->%d", what,
                      (unsigned long long) l[i].pool, l[i].seed, j,
                      pg->pg_upmap_items.from_to[j][0], pg->pg_upmap_items.from_to[j][1],
                      l[i].v[2 * j], l[i].v[2 * j + 1]);
      break;
    default:
      HEGEL_ASSERT (pg->pg_temp.len == l[i].len, "%s %llu.%x: len %d, model %d", what,
                    (unsigned long long) l[i].pool, l[i].seed, pg->pg_temp.len, l[i].len);
      for (j = 0; j < l[i].len; j++)
        HEGEL_ASSERT (pg->pg_temp.osds[j] == l[i].v[j], "%s %llu.%x osd %d: %d, model %d", what,
                      (unsigned long long) l[i].pool, l[i].seed, j, pg->pg_temp.osds[j],
                      l[i].v[j]);
      break;
    }
  }
}

static void check_pool (struct ceph_osdmap *map, const struct m_pool *p)
{
  struct ceph_pg_pool_info *pi = ceph_pg_pool_by_id (map, (u64) p->id);
  const char               *name = ceph_pg_pool_name_by_id (map, (u64) p->id);

  HEGEL_ASSERT (pi != NULL, "pool %lld (ev %u): not in the decoded map", (long long) p->id,
                (unsigned) p->ev);
  HEGEL_ASSERT (pi->id == p->id && pi->type == p->type && pi->size == p->size &&
                pi->min_size == p->min_size && pi->crush_ruleset == p->crush_ruleset &&
                pi->object_hash == p->object_hash,
                "pool %lld (ev %u): type/size/min_size/ruleset/hash %u/%u/%u/%u/%u, "
                "model %u/%u/%u/%u/%u", (long long) p->id, (unsigned) p->ev, (unsigned) pi->type,
                (unsigned) pi->size, (unsigned) pi->min_size, (unsigned) pi->crush_ruleset,
                (unsigned) pi->object_hash, (unsigned) p->type, (unsigned) p->size,
                (unsigned) p->min_size, (unsigned) p->crush_ruleset, (unsigned) p->object_hash);
  HEGEL_ASSERT (pi->pg_num == p->pg_num && pi->pgp_num == p->pgp_num &&
                pi->pg_num_mask == m_pg_mask (p->pg_num) &&
                pi->pgp_num_mask == m_pg_mask (p->pgp_num),
                "pool %lld (ev %u): pg_num %u mask %#x, pgp_num %u mask %#x; model %u %#x, %u %#x",
                (long long) p->id, (unsigned) p->ev, pi->pg_num, (unsigned) pi->pg_num_mask,
                pi->pgp_num, (unsigned) pi->pgp_num_mask, p->pg_num,
                (unsigned) m_pg_mask (p->pg_num), p->pgp_num, (unsigned) m_pg_mask (p->pgp_num));
  HEGEL_ASSERT (pi->flags == p->flags && pi->read_tier == p->read_tier &&
                pi->write_tier == p->write_tier &&
                pi->last_force_request_resend == p->lfrr,
                "pool %lld (ev %u): flags %#llx tiers %lld/%lld resend %u; "
                "model %#llx %lld/%lld %u", (long long) p->id, (unsigned) p->ev,
                (unsigned long long) pi->flags, (long long) pi->read_tier,
                (long long) pi->write_tier, pi->last_force_request_resend,
                (unsigned long long) p->flags, (long long) p->read_tier,
                (long long) p->write_tier, p->lfrr);
  if (p->has_name)
    HEGEL_ASSERT (name != NULL && strcmp (name, p->name) == 0, "pool %lld: name '%s', model '%s'",
                  (long long) p->id, name ? name : "(none)", p->name);
  else
    HEGEL_ASSERT (name == NULL, "pool %lld: name '%s', model has none", (long long) p->id, name);
}

/* everything but the CRUSH map */
static void check_map_state (struct ceph_osdmap *map, const struct m_map *m)
{
  uint32_t i;
  int      k;

  HEGEL_ASSERT (map->epoch == m->epoch && map->flags == m->flags && map->pool_max == m->pool_max &&
                map->max_osd == m->max_osd,
                "epoch/flags/pool_max/max_osd: %u/%#x/%u/%u, model %u/%#x/%u/%u", map->epoch,
                map->flags, map->pool_max, map->max_osd, m->epoch, m->flags, m->pool_max,
                m->max_osd);
  HEGEL_ASSERT (memcmp (&map->modified, m->modified, 8) == 0, "modified stamp differs");

  for (i = 0; i < m->max_osd; i++) {
    HEGEL_ASSERT (map->osd_state[i] == m->state[i] && map->osd_weight[i] == m->weight[i],
                  "osd%u: state %#x weight %#x, model %#x %#x", i, map->osd_state[i],
                  map->osd_weight[i], m->state[i], m->weight[i]);
    HEGEL_ASSERT (memcmp (&map->osd_addr[i], m->addr_img[i], 136) == 0,
                  "osd%u: address differs from the model (type %u nonce %#x family %u)", i,
                  (unsigned) map->osd_addr[i].type, (unsigned) map->osd_addr[i].nonce,
                  (unsigned) map->osd_addr[i].in_addr.ss_family);
    HEGEL_ASSERT (ceph_get_primary_affinity (map, (int) i) == m->aff[i],
                  "osd%u: primary affinity %#x, model %#x", i,
                  ceph_get_primary_affinity (map, (int) i), m->aff[i]);
  }

  HEGEL_ASSERT (t_rb_count (&map->pg_pools) == m->n_pools, "%d pools decoded, %d in the model",
                t_rb_count (&map->pg_pools), m->n_pools);
  for (k = 0; k < m->n_pools; k++)
    check_pool (map, &m->pools[k]);

  check_pgms (&map->pg_temp, m->pg_temp, m->n_pg_temp, M_PG_TEMP, "pg_temp");
  check_pgms (&map->primary_temp, m->primary_temp, m->n_primary_temp, M_PRIMARY_TEMP,
              "primary_temp");
  check_pgms (&map->pg_upmap, m->pg_upmap, m->n_pg_upmap, M_PG_UPMAP, "pg_upmap");
  check_pgms (&map->pg_upmap_items, m->pg_upmap_items, m->n_pg_upmap_items, M_PG_UPMAP_ITEMS,
              "pg_upmap_items");
}

static void check_map (struct ceph_osdmap *map, const struct m_map *m)
{
  HEGEL_ASSERT (memcmp (&map->fsid, m->fsid, 16) == 0 && memcmp (&map->created, m->created, 8) == 0,
                "fsid or created stamp differs");
  check_map_state (map, m);
  HEGEL_ASSERT (map->crush != NULL, "decoded map has no CRUSH map");
  check_crush (map->crush, &m->crush);
}

/* Decode the model's full map from an exact-size heap buffer.  Returns the
** kernel's result (a map or an ERR_PTR). */
static struct ceph_osdmap *t_decode_full (const m_buf *b, int msgr2)
{
  t_wire              w = t_wire_new (b->buf, b->len);
  void               *p = w.p;
  struct ceph_osdmap *map = ceph_osdmap_decode (&p, w.p + w.n, msgr2 != 0);

  t_wire_free (&w);
  return map;
}

#endif /* OSDMAP_MODEL_H */
