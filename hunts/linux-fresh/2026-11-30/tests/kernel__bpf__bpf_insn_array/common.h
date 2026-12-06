/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Shared by every test of this module: the kernel file itself (included
** below, so its static functions and struct bpf_insn_array are visible),
** the userspace definitions of the five kernel functions it calls, and the
** helpers that play the callers' part (map_create, BPF_MAP_FREEZE, a
** program to load).
**
** Configuration: 64-bit little-endian, CONFIG_BPF_SYSCALL=y (the file is
** only built then), CONFIG_DEBUG_INFO_BTF off (the id list is an array). */
#ifndef INSN_ARRAY_COMMON_H
#define INSN_ARRAY_COMMON_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hegel_c.h"
#include <linux/bpf.h>          /* shim/linux/bpf.h */

/* ---- bpf_map_area_alloc / _free ----
** Upstream: zeroed, NULL for size >= SIZE_MAX or when memory is short.
** Here: calloc of exactly `size` bytes, so ASan sees an access one byte
** past the map.  A test can make the next request fail, count live areas,
** or supply the memory itself (hooks). */

static long         shim_live_areas;        /* allocated, not yet freed */
static long         shim_area_requests;
static u64          shim_last_area_size;
static bool         shim_fail_next_area;
static void *     (*shim_area_alloc_hook) (u64 size);
static void       (*shim_area_free_hook) (void *base);

void *bpf_map_area_alloc (u64 size, int numa_node)
{
  void               *p;

  shim_area_requests++;
  shim_last_area_size = size;
  if (shim_fail_next_area) {
    shim_fail_next_area = false;
    return NULL;
  }
  if (size >= SIZE_MAX)
    return NULL;
  p = shim_area_alloc_hook ? shim_area_alloc_hook (size) : calloc (1, (size_t) size);
  if (p)
    shim_live_areas++;
  return p;
}

void bpf_map_area_free (void *base)
{
  if (!base)
    return;
  shim_live_areas--;
  if (shim_area_free_hook)
    shim_area_free_hook (base);
  else
    free (base);
}

/* Upstream also drops the per-fd access flags from map_flags and records the
** NUMA node and map_extra; insn_array_alloc_check() only lets map_flags == 0
** through, so a plain copy is the same thing here. */
void bpf_map_init_from_attr (struct bpf_map *map, union bpf_attr *attr)
{
  map->map_type = attr->map_type;
  map->key_size = attr->key_size;
  map->value_size = attr->value_size;
  map->max_entries = attr->max_entries;
  map->map_flags = attr->map_flags;
}

/* Referenced by insn_array_map_ops, defined in other kernel files, and not
** part of this module: no test calls them. */
int bpf_array_get_next_key (struct bpf_map *map, void *key, void *next_key)
{
  hegel_health_fail ("bpf_array_get_next_key is kernel/bpf/arraymap.c, not under test");
  return -EINVAL;
}

bool btf_type_is_i32 (const struct btf_type *t)
{
  hegel_health_fail ("btf_type_is_i32 is kernel/bpf/btf.c, not under test");
  return false;
}

bool btf_type_is_i64 (const struct btf_type *t)
{
  hegel_health_fail ("btf_type_is_i64 is kernel/bpf/btf.c, not under test");
  return false;
}

/* ---- the code under test, straight from the checkout ---- */

#include "bpf_insn_array.c"     /* -I$(KERNEL)/kernel/bpf */

/* ---- the callers' part ---- */

#define IA_VALUE_SIZE   ((u32) sizeof (struct bpf_insn_array_value))
#define IA_DELETED      ((u32) 0xffffffffu)   /* uapi: "(u32)-1" for a deleted instruction */

/* One-slot instructions, and the first slot of the only two-slot one. */
#define INSN_MOV_K      ((__u8) (BPF_ALU64 | BPF_MOV | BPF_K))    /* 0xb7 */
#define INSN_EXIT       ((__u8) (BPF_JMP | BPF_EXIT))             /* 0x95 */
#define INSN_JA         ((__u8) (BPF_JMP | BPF_JA))               /* 0x05 */
#define INSN_LD_IMM64   ((__u8) (BPF_LD | BPF_DW | BPF_IMM))      /* 0x18 */

static void ia_valid_attr (union bpf_attr *attr, u32 max_entries)
{
  memset (attr, 0, sizeof (*attr));
  attr->map_type = BPF_MAP_TYPE_INSN_ARRAY;
  attr->key_size = 4;
  attr->value_size = IA_VALUE_SIZE;
  attr->max_entries = max_entries;
  attr->map_flags = 0;
}

/* BPF_MAP_CREATE as map_create() in kernel/bpf/syscall.c runs it for this
** type: map_alloc_check, then map_alloc, then the ops pointer. */
static struct bpf_map *ia_create (u32 max_entries)
{
  union bpf_attr      attr;
  struct bpf_map     *map;
  int                 err;

  ia_valid_attr (&attr, max_entries);
  err = insn_array_map_ops.map_alloc_check (&attr);
  HEGEL_ASSERT (err == 0, "map_alloc_check refused key 4 / value %u / %u entries / no flags: %d",
                IA_VALUE_SIZE, max_entries, err);
  map = insn_array_map_ops.map_alloc (&attr);
  HEGEL_ASSERT (map != NULL && !IS_ERR (map), "map_alloc failed for %u entries", max_entries);
  map->ops = &insn_array_map_ops;
  return map;
}

static void ia_destroy (struct bpf_map *map)
{
  insn_array_map_ops.map_free (map);
}

/* BPF_MAP_UPDATE_ELEM with a value whose only non-zero field is orig_off. */
static long ia_set_orig (struct bpf_map *map, u32 index, u32 orig_off)
{
  struct bpf_insn_array_value val;

  memset (&val, 0, sizeof (val));
  val.orig_off = orig_off;
  return insn_array_map_ops.map_update_elem (map, &index, &val, BPF_ANY);
}

/* BPF_MAP_FREEZE: map_freeze() sets map->frozen under freeze_mutex, for good. */
static void ia_freeze (struct bpf_map *map)
{
  map->frozen = true;
}

/* BPF_MAP_LOOKUP_ELEM: the element, or NULL. */
static struct bpf_insn_array_value *ia_value (struct bpf_map *map, u32 index)
{
  return insn_array_map_ops.map_lookup_elem (map, &index);
}

/* The map's whole mutable state (values, then ips) as one case-owned block. */
static void *ia_snapshot (hegel_testcase *tc, struct bpf_map *map)
{
  struct bpf_insn_array *ia = cast_insn_array (map);
  size_t              vsz = (size_t) map->max_entries * sizeof (struct bpf_insn_array_value);
  size_t              isz = (size_t) map->max_entries * sizeof (long);
  char               *snap = hegel_alloc (tc, vsz + isz);

  memcpy (snap, ia->values, vsz);
  memcpy (snap + vsz, ia->ips, isz);
  return snap;
}

static void ia_assert_unchanged (struct bpf_map *map, const void *snap, const char *when)
{
  struct bpf_insn_array *ia = cast_insn_array (map);
  size_t              vsz = (size_t) map->max_entries * sizeof (struct bpf_insn_array_value);
  size_t              isz = (size_t) map->max_entries * sizeof (long);

  HEGEL_ASSERT (memcmp (snap, ia->values, vsz) == 0, "%s: the map's values changed", when);
  HEGEL_ASSERT (memcmp ((const char *) snap + vsz, ia->ips, isz) == 0,
                "%s: the map's jump table (ips) changed", when);
}

/* A program of `len` slots in an allocation of exactly that size (ASan sees a
** read of insnsi[len]), every slot zeroed until filled. */
static struct bpf_prog *prog_new (u32 len)
{
  size_t              size = sizeof (struct bpf_prog) + (size_t) len * sizeof (struct bpf_insn);
  struct bpf_prog    *prog = malloc (size);
  struct bpf_prog_aux *aux = calloc (1, sizeof (*aux));

  if (!prog || !aux)
    hegel_health_fail ("out of memory building a program");
  memset (prog, 0, size);
  prog->len = len;
  prog->aux = aux;
  return prog;
}

static void prog_free (struct bpf_prog *prog)
{
  if (!prog)
    return;
  free (prog->aux);
  free (prog);
}

/* Every slot a one-slot instruction: any offset below len is a valid target. */
static void prog_fill_plain (struct bpf_prog *prog)
{
  u32                 i;

  for (i = 0; i < prog->len; i++)
    prog->insnsi[i].code = INSN_MOV_K;
}

/* One-slot instructions mixed with two-slot ld_imm64 pairs.  second[i] says
** slot i is the second half of a pair: the generator's own record, which the
** tests use as the model of "not the start of an instruction".  A program
** never ends in the first half of a pair: the verifier rejects that before it
** looks at insn arrays. */
static void gen_prog_insns (hegel_testcase *tc, struct bpf_prog *prog, bool *second)
{
  static const __u8   one_slot[] = { INSN_MOV_K, INSN_EXIT, INSN_JA };
  u32                 i = 0;

  while (i < prog->len) {
    bool                pair = false;

    if (i + 1 < prog->len)
      pair = hegel_draw_int (tc, 0, 3) == 0;
    if (pair) {
      prog->insnsi[i].code = INSN_LD_IMM64;
      prog->insnsi[i + 1].code = 0;
      second[i] = false;
      second[i + 1] = true;
      i += 2;
    } else {
      prog->insnsi[i].code = one_slot[hegel_draw_int (tc, 0, 2)];
      second[i] = false;
      i++;
    }
  }
}

#endif /* INSN_ARRAY_COMMON_H */
