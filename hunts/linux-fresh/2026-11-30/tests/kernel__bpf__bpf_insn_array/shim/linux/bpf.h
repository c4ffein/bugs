/* SPDX-License-Identifier: GPL-2.0-only */
/* Userspace stand-in for include/linux/bpf.h (Linux v7.4-rc2), reduced to
** what kernel/bpf/bpf_insn_array.c uses.  Modified for hegel-c, 2026-11-30:
** the structures below keep only the members that file reads or writes (same
** names and types as upstream, not the same offsets), the map_ops members
** keep upstream's signatures, and everything else is a userspace stand-in.
** SPDX-FileCopyrightText: Copyright (c) 2011-2014 PLUMgrid, http://plumgrid.com
** SPDX-FileCopyrightText: 2026 c4ffein (userspace reduction)
**
** The uapi side (union bpf_attr, struct bpf_insn, struct bpf_insn_array_value,
** the BPF_* constants) is NOT reproduced here: it comes from the kernel's own
** tools/include/uapi/linux/bpf.h, identical to include/uapi for these. */
#ifndef FRESH_HUNT_SHIM_LINUX_BPF_H
#define FRESH_HUNT_SHIM_LINUX_BPF_H

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <linux/types.h>        /* $(KERNEL)/tools/include: u32, u64, atomic_t */
#include <uapi/linux/bpf.h>     /* $(KERNEL)/tools/include/uapi/linux/bpf.h */

/* ---- compiler / generic helpers (identity semantics) ---- */

#ifndef likely
#define likely(x)   __builtin_expect (!!(x), 1)
#endif
#ifndef unlikely
#define unlikely(x) __builtin_expect (!!(x), 0)
#endif

#ifndef container_of
#define container_of(ptr, type, member) \
  ((type *) ((char *) (ptr) - offsetof (type, member)))
#endif

/* A trailing flexible array; same layout as the kernel's wrapped form. */
#ifndef DECLARE_FLEX_ARRAY
#define DECLARE_FLEX_ARRAY(TYPE, NAME) TYPE NAME[]
#endif

#ifndef NUMA_NO_NODE
#define NUMA_NO_NODE (-1)
#endif

#define SHIM_MAX_ERRNO 4095

static inline void *ERR_PTR (long error)
{
  return (void *) error;
}

static inline long PTR_ERR (const void *ptr)
{
  return (long) ptr;
}

static inline bool IS_ERR (const void *ptr)
{
  return (unsigned long) ptr >= (unsigned long) -SHIM_MAX_ERRNO;
}

/* ---- locking: single-threaded tests, so a lock is nothing ----
** `guard(mutex)(&map->freeze_mutex);` becomes `(void)(&map->freeze_mutex);` */

struct mutex {
  int                 shim_unused;
};

#define guard(_name) (void)

/* ---- atomics: single-threaded, plain loads and stores on tools' atomic_t ---- */

static inline int atomic_read (const atomic_t *v)
{
  return v->counter;
}

static inline int atomic_xchg (atomic_t *v, int new_val)
{
  int old = v->counter;

  v->counter = new_val;
  return old;
}

static inline void atomic_set_release (atomic_t *v, int i)
{
  v->counter = i;
}

/* ---- BTF: opaque here; the two predicates are defined in common.h ---- */

struct btf;
struct btf_type;

bool btf_type_is_i32 (const struct btf_type *t);
bool btf_type_is_i64 (const struct btf_type *t);

/* !CONFIG_DEBUG_INFO_BTF form: an id list is a zeroed array. */
#define BTF_ID_LIST_SINGLE(name, prefix, typename) \
  static u32 name[1] __attribute__ ((unused));

/* ---- maps ---- */

struct bpf_map;
struct bpf_prog_aux;

struct bpf_map_ops {
  int (*map_alloc_check) (union bpf_attr *attr);
  struct bpf_map *(*map_alloc) (union bpf_attr *attr);
  void (*map_free) (struct bpf_map *map);
  int (*map_get_next_key) (struct bpf_map *map, void *key, void *next_key);
  void *(*map_lookup_elem) (struct bpf_map *map, void *key);
  long (*map_update_elem) (struct bpf_map *map, void *key, void *value, u64 flags);
  long (*map_delete_elem) (struct bpf_map *map, void *key);
  int (*map_check_btf) (struct bpf_map *map,
                        const struct btf *btf,
                        const struct btf_type *key_type,
                        const struct btf_type *value_type);
  int (*map_direct_value_addr) (const struct bpf_map *map, u64 *imm, u32 off);
  u64 (*map_mem_usage) (const struct bpf_map *map);
  int *map_btf_id;
};

struct bpf_map {
  const struct bpf_map_ops *ops;
  enum bpf_map_type   map_type;
  u32                 key_size;
  u32                 value_size;
  u32                 max_entries;
  u32                 map_flags;
  struct mutex        freeze_mutex;
  bool                frozen;
};

/* Zeroed allocation of exactly `size` bytes; defined in common.h. */
void *bpf_map_area_alloc (u64 size, int numa_node);
void bpf_map_area_free (void *base);
void bpf_map_init_from_attr (struct bpf_map *map, union bpf_attr *attr);
int bpf_array_get_next_key (struct bpf_map *map, void *key, void *next_key);

/* No special fields in an insn array value (map->record is NULL there), so
** upstream's bpf_obj_memcpy() is a plain copy of value_size bytes. */
static inline void copy_map_value (struct bpf_map *map, void *dst, void *src)
{
  memcpy (dst, src, map->value_size);
}

/* ---- programs ---- */

struct bpf_prog_aux {
  u32                 used_map_cnt;
  u32                 subprog_start;
  struct bpf_map **   used_maps;
};

struct bpf_prog {
  u32                 len;
  struct bpf_prog_aux *aux;
  struct bpf_insn     insnsi[];
};

/* ---- what bpf_insn_array.c exports ---- */

int bpf_insn_array_init (struct bpf_map *map, const struct bpf_prog *prog);
int bpf_insn_array_ready (struct bpf_map *map);
void bpf_insn_array_release (struct bpf_map *map);
void bpf_insn_array_adjust (struct bpf_map *map, u32 first, u32 len);
void bpf_insn_array_adjust_after_remove (struct bpf_map *map, u32 off, u32 len);
void bpf_prog_update_insn_ptrs (struct bpf_prog *prog, u32 *offsets, void *image);

#endif /* FRESH_HUNT_SHIM_LINUX_BPF_H */
