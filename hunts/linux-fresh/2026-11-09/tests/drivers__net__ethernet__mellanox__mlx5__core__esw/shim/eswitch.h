/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
** Stand-in for drivers/net/ethernet/mellanox/mlx5/core/eswitch.h (and what
** it pulls in) for esw/qos.c and esw/vporttbl.c, each #included whole by a
** test.  Found before the real header because shim/ is first on the include
** path and neither .c has an eswitch.h next to it.
**
** - A fake firmware scheduling-element table (mlx5_fw[]): create / modify /
**   destroy keep it, and record a violation when the driver references an
**   element that is not live, gives a non-TSAR parent, or destroys an
**   element that still has live children.
** - Failure injection: mlx5_shim_fw_fail_at / mlx5_shim_alloc_fail_at make
**   the N-th firmware command / allocation from now fail (0 = never).
** - kzalloc/kfree count live blocks; WARN_ON counts (non-fatal, as in the
**   kernel); mutexes check misuse; lockdep_assert_held checks the holder.
** - Flow tables (for vporttbl.c) are counted objects; the namespace lookup
**   can be made to fail.
*/
#ifndef MLX5_SHIM_ESWITCH_H
#define MLX5_SHIM_ESWITCH_H

#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hegel_c.h"

#define CONFIG_MLX5_ESWITCH 1

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

#define __packed __attribute__((packed))

/* ---- generic helpers ---- */
#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))
#define min_t(type, x, y) ({ type __x = (x); type __y = (y); __x < __y ? __x : __y; })
#define max_t(type, x, y) ({ type __x = (x); type __y = (y); __x > __y ? __x : __y; })
#define ARRAY_SIZE(a) (sizeof (a) / sizeof ((a)[0]))
#define container_of(ptr, type, member) ((type *) ((char *) (ptr) - offsetof (type, member)))

static int mlx5_shim_warns;
static char mlx5_shim_warn_where[128];
static inline void mlx5_shim_warn (const char *file, int line)
{
  if (!mlx5_shim_warns)
    snprintf (mlx5_shim_warn_where, sizeof mlx5_shim_warn_where, "%s:%d", file, line);
  mlx5_shim_warns++;
}
#define WARN_ON(cond) ({ int __c = !!(cond); if (__c) mlx5_shim_warn (__FILE__, __LINE__); __c; })

static char mlx5_shim_log_buf[512];
static inline void mlx5_shim_log (const char *fmt, ...)
{
  va_list ap;
  va_start (ap, fmt);
  vsnprintf (mlx5_shim_log_buf, sizeof mlx5_shim_log_buf, fmt, ap);
  va_end (ap);
}
#define pr_err(...) mlx5_shim_log (__VA_ARGS__)
#define esw_warn(dev, ...) ((void) (dev), mlx5_shim_log (__VA_ARGS__))

/* ---- ERR_PTR ---- */
#define MAX_ERRNO 4095
static inline void *ERR_PTR (long err) { return (void *) err; }
static inline long PTR_ERR (const void *p) { return (long) p; }
static inline bool IS_ERR (const void *p) { return (unsigned long) p >= (unsigned long) -MAX_ERRNO; }

/* ---- allocation ---- */
static long mlx5_shim_live_allocs;
static unsigned long mlx5_shim_alloc_fail_at;   /* N-th allocation from now fails; 0 = never */
static inline void *mlx5_shim_zalloc (size_t n)
{
  void *p;
  if (mlx5_shim_alloc_fail_at && --mlx5_shim_alloc_fail_at == 0)
    return NULL;
  p = calloc (1, n ? n : 1);
  if (p)
    mlx5_shim_live_allocs++;
  return p;
}
static inline void kfree (const void *p)
{
  if (!p)
    return;
  mlx5_shim_live_allocs--;
  free ((void *) p);
}
#define kzalloc_obj(P, ...) ((typeof (P) *) mlx5_shim_zalloc (sizeof (typeof (P))))
#define kzalloc_objs(P, COUNT, ...) \
  ((typeof (P) *) mlx5_shim_zalloc (sizeof (typeof (P)) * (size_t) (COUNT)))

/* ---- lists (kernel semantics, poison on delete) ---- */
struct list_head { struct list_head *next, *prev; };
#define LIST_POISON1 ((void *) 0x100)
#define LIST_POISON2 ((void *) 0x122)
static inline void INIT_LIST_HEAD (struct list_head *l) { l->next = l; l->prev = l; }
static inline void __list_add (struct list_head *n, struct list_head *prev, struct list_head *next)
{
  next->prev = n; n->next = next; n->prev = prev; prev->next = n;
}
static inline void list_add_tail (struct list_head *n, struct list_head *h) { __list_add (n, h->prev, h); }
static inline void __list_del_entry (struct list_head *e)
{
  e->next->prev = e->prev;
  e->prev->next = e->next;
}
static inline void list_del (struct list_head *e)
{
  __list_del_entry (e);
  e->next = LIST_POISON1;
  e->prev = LIST_POISON2;
}
static inline void list_del_init (struct list_head *e) { __list_del_entry (e); INIT_LIST_HEAD (e); }
static inline int list_empty (const struct list_head *h) { return h->next == h; }
#define list_entry(ptr, type, member) container_of (ptr, type, member)
#define list_first_entry(ptr, type, member) list_entry ((ptr)->next, type, member)
#define list_next_entry(pos, member) list_entry ((pos)->member.next, typeof (*(pos)), member)
#define list_for_each_entry(pos, head, member)                          \
  for (pos = list_first_entry (head, typeof (*pos), member);           \
       &pos->member != (head); pos = list_next_entry (pos, member))
#define list_for_each_entry_safe(pos, n, head, member)                  \
  for (pos = list_first_entry (head, typeof (*pos), member),           \
       n = list_next_entry (pos, member);                               \
       &pos->member != (head); pos = n, n = list_next_entry (n, member))

/* ---- hlist / hashtable ---- */
struct hlist_node { struct hlist_node *next, **pprev; };
struct hlist_head { struct hlist_node *first; };
#define DECLARE_HASHTABLE(name, bits) struct hlist_head name[1 << (bits)]
static inline void hlist_add_head (struct hlist_node *n, struct hlist_head *h)
{
  n->next = h->first;
  if (h->first)
    h->first->pprev = &n->next;
  h->first = n;
  n->pprev = &h->first;
}
static inline void hlist_del_init (struct hlist_node *n)
{
  if (!n->pprev)
    return;
  *n->pprev = n->next;
  if (n->next)
    n->next->pprev = n->pprev;
  n->next = NULL;
  n->pprev = NULL;
}
#define hlist_entry_safe(ptr, type, member) \
  ({ typeof (ptr) ____p = (ptr); ____p ? container_of (____p, type, member) : NULL; })
#define hash_add(t, node, key) hlist_add_head (node, &(t)[(u32) (key) % ARRAY_SIZE (t)])
#define hash_del(node) hlist_del_init (node)
#define hash_for_each_possible(t, obj, member, key)                                          \
  for (obj = hlist_entry_safe ((t)[(u32) (key) % ARRAY_SIZE (t)].first, typeof (*(obj)), member); \
       obj; obj = hlist_entry_safe ((obj)->member.next, typeof (*(obj)), member))

/* jhash stand-in: FNV-1a, or a constant when mlx5_shim_hash_degenerate is set
** (every key in one bucket, so lookups rely on the key compare alone). */
static int mlx5_shim_hash_degenerate;
static inline u32 jhash (const void *key, u32 len, u32 initval)
{
  const u8 *p = key;
  u32 h = 2166136261u ^ initval, i;
  if (mlx5_shim_hash_degenerate)
    return 7;
  for (i = 0; i < len; i++)
    h = (h ^ p[i]) * 16777619u;
  return h;
}

/* ---- locks ---- */
struct mutex { int held; };
static int mlx5_shim_locks_held;
static inline void mutex_lock (struct mutex *m)
{
  if (m->held)
    hegel_fail_with_origin ("mlx5 shim: mutex_lock on a held mutex",
                            "mutex_lock on a mutex already held (deadlock)");
  m->held = 1;
  mlx5_shim_locks_held++;
}
static inline void mutex_unlock (struct mutex *m)
{
  if (!m->held)
    hegel_fail_with_origin ("mlx5 shim: mutex_unlock of an unheld mutex",
                            "mutex_unlock of a mutex that is not held");
  m->held = 0;
  mlx5_shim_locks_held--;
}
#define lockdep_assert_held(m)                                                    \
  do {                                                                            \
    if (!(m)->held)                                                               \
      hegel_fail_with_origin ("mlx5 shim: lockdep_assert_held",                   \
                              "lockdep_assert_held: lock not held at " __FILE__); \
  } while (0)

struct devlink;
static inline void devl_lock (struct devlink *d) { (void) d; }
static inline void devl_unlock (struct devlink *d) { (void) d; }
static inline void devl_assert_locked (struct devlink *d) { (void) d; }

/* ---- refcount ---- */
typedef struct { int refs; } refcount_t;
static inline void refcount_set (refcount_t *r, int n) { r->refs = n; }
static inline bool refcount_inc_not_zero (refcount_t *r)
{
  if (!r->refs)
    return false;
  r->refs++;
  return true;
}
static inline bool refcount_dec_and_test (refcount_t *r)
{
  if (r->refs <= 0) {
    mlx5_shim_warn ("refcount_dec_and_test underflow", 0);
    return false;
  }
  return --r->refs == 0;
}

/* ---- netlink / devlink ---- */
struct netlink_ext_ack { const char *msg; char buf[160]; };
#define NL_SET_ERR_MSG_MOD(extack, m) do { if (extack) (extack)->msg = (m); } while (0)
#define NL_SET_ERR_MSG_FMT_MOD(extack, fmt, ...)                                    \
  do {                                                                              \
    if (extack) {                                                                   \
      snprintf ((extack)->buf, sizeof (extack)->buf, fmt, ##__VA_ARGS__);           \
      (extack)->msg = (extack)->buf;                                                \
    }                                                                               \
  } while (0)
#define DEVLINK_RATE_TCS_MAX 8
#define DEVLINK_ESWITCH_ENCAP_MODE_NONE 0
#define SPEED_UNKNOWN -1

struct mlx5_eswitch;
struct devlink { struct mlx5_eswitch *esw; };
struct devlink_rate { struct devlink *devlink; };

static inline u64 div_u64_rem (u64 dividend, u32 divisor, u32 *remainder)
{
  *remainder = (u32) (dividend % divisor);
  return dividend / divisor;
}

/* ---- device, caps ---- */
struct mlx5_shim_caps {
  u32 qos, vhca_id;                                   /* MLX5_CAP_GEN */
  u32 esw_scheduling, esw_bw_share, max_tsar_bw_share; /* MLX5_CAP_QOS */
  u32 log_esw_max_sched_depth, esw_cross_esw_sched;
  /* not caps, but device facts the shim answers from */
  u8  max_tc;
  u32 link_speed_max;
  bool elem_tsar, elem_vport, elem_vport_tc, elem_rate_limit;
  bool tsar_dwrr, tsar_tc_arb;
};
#define MLX5_CAP_GEN(dev, field) ((dev)->caps.field)
#define MLX5_CAP_QOS(dev, field) ((dev)->caps.field)

struct mlx5_core_dev {
  struct devlink *shd;
  struct { struct mlx5_eswitch *eswitch; } priv;
  struct mlx5_shim_caps caps;
};

struct mlx5_esw_sched_node;
struct mlx5_vport {
  struct mlx5_core_dev *dev;
  u16 vport;
  struct {
    struct mlx5_esw_sched_node *sched_node;
    struct mlx5_esw_sched_node **sched_nodes;
  } qos;
};

#define MLX5_ESWITCH_LEGACY 1
#define MLX5_ESWITCH_OFFLOADS 2
#define MLX5_SHIM_MAX_VPORTS 8

struct mlx5_eswitch {
  struct mlx5_core_dev *dev;
  struct mutex state_lock;
  struct { refcount_t refcnt; struct mlx5_esw_sched_node *root; } qos;
  int mode;
  struct { int encap; } offloads;
  struct { int large_group_num; } params;
  struct {
    struct {
      struct {
        DECLARE_HASHTABLE (table, 8);
        struct mutex lock;
      } vports;
    } offloads;
  } fdb_table;
  struct mlx5_vport vports[MLX5_SHIM_MAX_VPORTS];
  int nvports;
};

static inline bool mlx5_esw_allowed (const struct mlx5_eswitch *esw) { return esw != NULL; }
static inline struct mlx5_eswitch *mlx5_devlink_eswitch_get (struct devlink *d)
{
  return d->esw ? d->esw : ERR_PTR (-EOPNOTSUPP);
}
static inline struct mlx5_vport *mlx5_eswitch_get_vport (struct mlx5_eswitch *esw, u16 n)
{
  if (n >= esw->nvports)
    return ERR_PTR (-EINVAL);
  return &esw->vports[n];
}
static inline u8 mlx5_max_tc (struct mlx5_core_dev *dev) { return dev->caps.max_tc; }
static inline bool mlx5_lag_is_active (struct mlx5_core_dev *dev) { (void) dev; return false; }
static inline int mlx5_lag_query_bond_speed (struct mlx5_core_dev *dev, u32 *s)
{
  (void) dev; (void) s;
  return -EOPNOTSUPP;
}
static inline int mlx5_port_max_linkspeed (struct mlx5_core_dev *dev, u32 *s)
{
  *s = dev->caps.link_speed_max;
  return 0;
}

/* ---- scheduling contexts (MLX5_SET on named fields of a stand-in layout) ---- */
struct mlx5_shim_attr_tsar_element { u32 tsar_type, traffic_class; };
struct mlx5_shim_attr_vport_element {
  u32 vport_number, eswitch_owner_vhca_id_valid, eswitch_owner_vhca_id;
};
struct mlx5_shim_attr_vport_tc_element {
  u32 vport_number, traffic_class, eswitch_owner_vhca_id_valid, eswitch_owner_vhca_id;
};
struct mlx5_shim_attr_scheduling_context {
  u32 element_type, parent_element_id, max_average_bw, bw_share, max_bw_obj_id;
  u32 element_attributes[8];
};
#define MLX5_ST_SZ_DW(typ) (sizeof (struct mlx5_shim_attr_##typ) / 4)
#define MLX5_SET(typ, p, fld, v) (((struct mlx5_shim_attr_##typ *) (p))->fld = (u32) (v))
#define MLX5_GET(typ, p, fld) (((const struct mlx5_shim_attr_##typ *) (p))->fld)
#define MLX5_ADDR_OF(typ, p, fld) ((void *) &((struct mlx5_shim_attr_##typ *) (p))->fld)

#define SCHEDULING_HIERARCHY_E_SWITCH 0x2
#define SCHEDULING_CONTEXT_ELEMENT_TYPE_TSAR 0x0
#define SCHEDULING_CONTEXT_ELEMENT_TYPE_VPORT 0x1
#define SCHEDULING_CONTEXT_ELEMENT_TYPE_VPORT_TC 0x2
#define SCHEDULING_CONTEXT_ELEMENT_TYPE_PARA_VPORT_TC 0x3
#define SCHEDULING_CONTEXT_ELEMENT_TYPE_RATE_LIMIT 0x4
#define TSAR_ELEMENT_TSAR_TYPE_DWRR 0x0
#define TSAR_ELEMENT_TSAR_TYPE_ROUND_ROBIN 0x1
#define TSAR_ELEMENT_TSAR_TYPE_ETS 0x2
#define TSAR_ELEMENT_TSAR_TYPE_TC_ARB 0x3
#define MODIFY_SCHEDULING_ELEMENT_IN_MODIFY_BITMASK_BW_SHARE 0x1
#define MODIFY_SCHEDULING_ELEMENT_IN_MODIFY_BITMASK_MAX_AVERAGE_BW 0x2

/* ---- fake firmware ---- */
struct mlx5_fw_elem {
  int live;
  u32 type, tsar_type, parent, bw_share, max_average_bw, max_bw_obj_id, vport, tc;
};
#define MLX5_FW_MAX 8192
static struct mlx5_fw_elem mlx5_fw[MLX5_FW_MAX];
static u32 mlx5_fw_next = 1;                /* ids are never reused; 0 = no parent */
static int mlx5_fw_live;
static int mlx5_fw_violations;
static char mlx5_fw_violation_msg[160];
static unsigned long mlx5_shim_fw_fail_at;  /* N-th command from now fails; 0 = never */

static inline void mlx5_fw_violation (const char *what, u32 id)
{
  if (!mlx5_fw_violations)
    snprintf (mlx5_fw_violation_msg, sizeof mlx5_fw_violation_msg, "%s (element %u)", what, id);
  mlx5_fw_violations++;
}
static inline int mlx5_fw_is_live (u32 id) { return id && id < MLX5_FW_MAX && mlx5_fw[id].live; }
static inline int mlx5_fw_inject (void)
{
  return mlx5_shim_fw_fail_at && --mlx5_shim_fw_fail_at == 0;
}

static inline bool mlx5_qos_element_type_supported (struct mlx5_core_dev *dev, int type, u8 h)
{
  (void) h;
  switch (type) {
  case SCHEDULING_CONTEXT_ELEMENT_TYPE_TSAR: return dev->caps.elem_tsar;
  case SCHEDULING_CONTEXT_ELEMENT_TYPE_VPORT: return dev->caps.elem_vport;
  case SCHEDULING_CONTEXT_ELEMENT_TYPE_VPORT_TC: return dev->caps.elem_vport_tc;
  case SCHEDULING_CONTEXT_ELEMENT_TYPE_RATE_LIMIT: return dev->caps.elem_rate_limit;
  }
  return false;
}
static inline bool mlx5_qos_tsar_type_supported (struct mlx5_core_dev *dev, int type, u8 h)
{
  (void) h;
  if (!dev->caps.elem_tsar)
    return false;
  if (type == TSAR_ELEMENT_TSAR_TYPE_DWRR) return dev->caps.tsar_dwrr;
  if (type == TSAR_ELEMENT_TSAR_TYPE_TC_ARB) return dev->caps.tsar_tc_arb;
  return false;
}

static inline int mlx5_create_scheduling_element_cmd (struct mlx5_core_dev *dev, u8 hierarchy,
                                                      void *ctx, u32 *element_id)
{
  struct mlx5_shim_attr_scheduling_context *c = ctx;
  const u32 *attr = c->element_attributes;
  u32 id;

  (void) dev; (void) hierarchy;
  if (mlx5_fw_inject ())
    return -EIO;
  if (c->parent_element_id && !mlx5_fw_is_live (c->parent_element_id)) {
    mlx5_fw_violation ("create under a parent that is not live", c->parent_element_id);
    return -EINVAL;
  }
  if (c->parent_element_id && mlx5_fw[c->parent_element_id].type != SCHEDULING_CONTEXT_ELEMENT_TYPE_TSAR) {
    mlx5_fw_violation ("create under a parent that is not a TSAR", c->parent_element_id);
    return -EINVAL;
  }
  if (c->max_bw_obj_id && !mlx5_fw_is_live (c->max_bw_obj_id)) {
    mlx5_fw_violation ("create referencing a rate limiter that is not live", c->max_bw_obj_id);
    return -EINVAL;
  }
  if (mlx5_fw_next >= MLX5_FW_MAX)
    return -ENOSPC;
  id = mlx5_fw_next++;
  memset (&mlx5_fw[id], 0, sizeof mlx5_fw[id]);
  mlx5_fw[id].live = 1;
  mlx5_fw[id].type = c->element_type;
  mlx5_fw[id].parent = c->parent_element_id;
  mlx5_fw[id].bw_share = c->bw_share;
  mlx5_fw[id].max_average_bw = c->max_average_bw;
  mlx5_fw[id].max_bw_obj_id = c->max_bw_obj_id;
  if (c->element_type == SCHEDULING_CONTEXT_ELEMENT_TYPE_TSAR) {
    mlx5_fw[id].tsar_type = attr[0];
    mlx5_fw[id].tc = attr[1];
  } else {
    mlx5_fw[id].vport = attr[0];
    if (c->element_type == SCHEDULING_CONTEXT_ELEMENT_TYPE_VPORT_TC)
      mlx5_fw[id].tc = attr[1];
  }
  mlx5_fw_live++;
  *element_id = id;
  return 0;
}

static inline int mlx5_modify_scheduling_element_cmd (struct mlx5_core_dev *dev, u8 hierarchy,
                                                      void *ctx, u32 element_id, u32 bitmask)
{
  struct mlx5_shim_attr_scheduling_context *c = ctx;

  (void) dev; (void) hierarchy;
  if (mlx5_fw_inject ())
    return -EIO;
  if (!mlx5_fw_is_live (element_id)) {
    mlx5_fw_violation ("modify of an element that is not live", element_id);
    return -EINVAL;
  }
  if (bitmask & MODIFY_SCHEDULING_ELEMENT_IN_MODIFY_BITMASK_BW_SHARE)
    mlx5_fw[element_id].bw_share = c->bw_share;
  if (bitmask & MODIFY_SCHEDULING_ELEMENT_IN_MODIFY_BITMASK_MAX_AVERAGE_BW)
    mlx5_fw[element_id].max_average_bw = c->max_average_bw;
  return 0;
}

static inline int mlx5_destroy_scheduling_element_cmd (struct mlx5_core_dev *dev, u8 hierarchy,
                                                       u32 element_id)
{
  u32 i;

  (void) dev; (void) hierarchy;
  if (mlx5_fw_inject ())
    return -EIO;
  if (!mlx5_fw_is_live (element_id)) {
    mlx5_fw_violation ("destroy of an element that is not live", element_id);
    return -EINVAL;
  }
  for (i = 1; i < mlx5_fw_next; i++)
    if (mlx5_fw[i].live && (mlx5_fw[i].parent == element_id || mlx5_fw[i].max_bw_obj_id == element_id)) {
      mlx5_fw_violation ("destroy of an element that still has live children", element_id);
      return -EBUSY;
    }
  mlx5_fw[element_id].live = 0;
  mlx5_fw_live--;
  return 0;
}

/* ---- tracepoints: no-ops ---- */
#define trace_mlx5_esw_node_qos_config(...)  do { } while (0)
#define trace_mlx5_esw_node_qos_create(...)  do { } while (0)
#define trace_mlx5_esw_node_qos_destroy(...) do { } while (0)
#define trace_mlx5_esw_vport_qos_config(...) do { } while (0)
#define trace_mlx5_esw_vport_qos_create(...) do { } while (0)
#define trace_mlx5_esw_vport_qos_destroy(...) do { } while (0)

/* ---- flow tables (vporttbl.c) ---- */
struct mlx5_flow_namespace { int id; };
struct mlx5_flow_table { int live; int max_fte; int max_num_groups; u32 flags; int prio; };
struct mlx5_flow_table_attr {
  int prio;
  int max_fte;
  u32 level;
  u32 flags;
  struct { int max_num_groups; int num_reserved_entries; } autogroup;
};
#define MLX5_FLOW_NAMESPACE_FDB 1
#define FDB_PER_VPORT 3
#define MLX5_FLOW_TABLE_TUNNEL_EN_REFORMAT (1u << 0)
#define MLX5_FLOW_TABLE_TUNNEL_EN_DECAP (1u << 1)

static struct mlx5_flow_namespace mlx5_shim_fdb_ns;
static int mlx5_shim_no_fdb_ns;
static long mlx5_shim_live_tables;
static inline struct mlx5_flow_namespace *mlx5_get_flow_namespace (struct mlx5_core_dev *dev, int type)
{
  (void) dev;
  if (type != MLX5_FLOW_NAMESPACE_FDB || mlx5_shim_no_fdb_ns)
    return NULL;
  return &mlx5_shim_fdb_ns;
}
static inline struct mlx5_flow_table *
mlx5_create_auto_grouped_flow_table (struct mlx5_flow_namespace *ns, struct mlx5_flow_table_attr *a)
{
  struct mlx5_flow_table *ft;
  (void) ns;
  if (mlx5_fw_inject ())
    return ERR_PTR (-EIO);
  ft = calloc (1, sizeof *ft);
  if (!ft)
    return ERR_PTR (-ENOMEM);
  ft->live = 1;
  ft->max_fte = a->max_fte;
  ft->max_num_groups = a->autogroup.max_num_groups;
  ft->flags = a->flags;
  ft->prio = a->prio;
  mlx5_shim_live_tables++;
  return ft;
}
static inline int mlx5_destroy_flow_table (struct mlx5_flow_table *ft)
{
  if (!ft->live)
    hegel_fail_with_origin ("mlx5 shim: flow table destroyed twice", "flow table destroyed twice");
  ft->live = 0;
  mlx5_shim_live_tables--;
  free (ft);
  return 0;
}

/* ---- vporttbl.c's interface (eswitch.h declarations) ---- */
struct esw_vport_tbl_namespace {
  int max_fte;
  int max_num_groups;
  u32 flags;
};
struct mlx5_vport_tbl_attr {
  u32 chain;
  u16 prio;
  u16 vport;
  struct esw_vport_tbl_namespace *vport_ns;
};
struct mlx5_flow_table *mlx5_esw_vporttbl_get (struct mlx5_eswitch *esw,
                                               struct mlx5_vport_tbl_attr *attr);
void mlx5_esw_vporttbl_put (struct mlx5_eswitch *esw, struct mlx5_vport_tbl_attr *attr);

int mlx5_esw_qos_modify_vport_rate (struct mlx5_eswitch *esw, u16 vport_num, u32 rate_mbps);

#endif /* MLX5_SHIM_ESWITCH_H */
