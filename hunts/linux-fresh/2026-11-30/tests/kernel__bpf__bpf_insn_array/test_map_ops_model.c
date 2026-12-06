/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    kernel/bpf/bpf_insn_array.c  insn_array_map_ops: map_alloc_check,
**            map_alloc, map_free, map_lookup_elem, map_update_elem,
**            map_delete_elem, map_direct_value_addr, map_mem_usage
** Property:  before any program uses it, the map is a fixed array of
**            max_entries values of which userspace can set orig_off only:
**            creation is refused unless key is 4 bytes, value is exactly
**            struct bpf_insn_array_value and max_entries > 0; a fresh map
**            reads as zeros; update stores orig_off at an in-range index and
**            nothing else (not the caller's padding), and refuses an
**            out-of-range index (-E2BIG), BPF_NOEXIST (-EEXIST) and a value
**            with xlated_off or jitted_off set (-EINVAL); lookup is NULL
**            exactly out of range; delete always fails; the direct value
**            address plus the offset is slot off/8 of the jump table, inside
**            the allocation, for exactly the long-aligned offsets below
**            max_entries * 8; values and jump table fit the allocation that
**            map_mem_usage reports.
** Contract:  include/uapi/linux/bpf.h:7901-7906 ("Values ... must be of this
**            type", "The other fields must be set to 0");
**            bpf_insn_array.c:53 ("ips are allocated right after the
**            insn_array->values[] array"), :58 ("BPF programs aren't allowed
**            to write to the map"), :128 ("this map is a jump table");
**            callers kernel/bpf/syscall.c:1464/1553 (map_create: check, then
**            alloc), kernel/bpf/verifier.c:21618-21627 (direct value address,
**            then `addr += off`), verifier.c:5218 (the accessible region is
**            max_entries * sizeof(long)); update flags reaching the map are
**            BPF_ANY / BPF_EXIST / BPF_NOEXIST as for every array-like map
**            (uapi bpf.h:1443).
** Inputs:    attrs around the valid one (max_entries 0, key sizes 0..16,
**            value sizes 0..4096); maps of 1..64 entries; up to 40
**            operations with indexes in range, at max_entries, with bit 31
**            set and anywhere in u32; values in an exact 16-byte heap buffer
**            with arbitrary padding; offsets aligned, unaligned, just past
**            the table and near U32_MAX.
** Would catch: a value_size other than 16 let through (update then copies
**            value_size bytes into a 16-byte stack value: ASan); an
**            off-by-one or signed index check in lookup / update (ASan or a
**            non-NULL lookup); xlated_off or padding taken from userspace;
**            the jump table overlapping the values or the end of the
**            allocation; the direct address already including the offset
**            (the caller adds it again).
** Artifact risk: map_flags is always 0 (which non-zero flags must be refused
**            is not written down anywhere).  With several things wrong in one
**            update, any of the matching errnos is accepted.  The jump table
**            address is compared with the ips member read from the struct. */

#include "common.h"

#define MAX_ENTRIES  64
#define MAX_OPS      40

static u32 draw_index (hegel_testcase *tc, u32 n)
{
  switch (hegel_draw_int (tc, 0, 7)) {
  case 0:                                         /* the first two invalid indexes */
    return n + (u32) hegel_draw_int (tc, 0, 1);
  case 1:                                         /* anywhere */
    return (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  case 2:                                         /* a valid index with the sign bit set */
    return 0x80000000u + (u32) hegel_draw_int (tc, 0, (int) n - 1);
  default:
    return (u32) hegel_draw_int (tc, 0, (int) n - 1);
  }
}

static u32 draw_u32_edgy (hegel_testcase *tc)
{
  switch (hegel_draw_int (tc, 0, 3)) {
  case 0:
    return UINT32_MAX - (u32) hegel_draw_int (tc, 0, 1);
  case 1:
    return (u32) hegel_draw_int (tc, 0, 64);
  default:
    return (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  }
}

static u32 draw_direct_off (hegel_testcase *tc, u32 n)
{
  u32                 slot;

  switch (hegel_draw_int (tc, 0, 5)) {
  case 0:                                         /* just past the table */
    return 8 * n + 8 * (u32) hegel_draw_int (tc, 0, 1);
  case 1:                                         /* inside the table, not on a slot */
    slot = (u32) hegel_draw_int (tc, 0, (int) n - 1);
    return 8 * slot + (u32) hegel_draw_int (tc, 1, 7);
  case 2:
    return (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
  case 3:
    return UINT32_MAX - (u32) hegel_draw_int (tc, 0, 15);
  default:                                        /* a slot */
    return 8 * (u32) hegel_draw_int (tc, 0, (int) n - 1);
  }
}

static void check_lookup (struct bpf_map *map, const u32 *model, u32 idx)
{
  void               *p = insn_array_map_ops.map_lookup_elem (map, &idx);

  if (idx >= map->max_entries) {
    HEGEL_ASSERT (p == NULL, "lookup of index %u in a map of %u entries returned an element", idx,
                  map->max_entries);
  } else {
    struct bpf_insn_array_value exp;

    memset (&exp, 0, sizeof (exp));
    exp.orig_off = model[idx];
    HEGEL_ASSERT (p != NULL, "lookup of index %u in a map of %u entries failed", idx,
                  map->max_entries);
    HEGEL_ASSERT_BYTES_EQ (p, &exp, sizeof (exp), "entry %u: orig_off as last set, the rest zero",
                           idx);
  }
}

static void test_map_ops (hegel_testcase *tc)
{
  static const u32    key_sizes[] = { 0, 1, 2, 3, 5, 8, 16 };
  static const u32    value_sizes[] = { 0, 4, 8, 12, 15, 17, 24, 32, 4096 };
  union bpf_attr      attr;
  struct bpf_map     *map;
  struct bpf_insn_array *ia;
  u32                 model[MAX_ENTRIES];
  u32                 n;
  u64                 size;
  bool                attr_ok;
  int                 n_ops;
  int                 op;
  int                 err;
  u32                 i;

  memset (model, 0, sizeof (model));
  shim_live_areas = 0;

  /* ---- creation ---- */
  ia_valid_attr (&attr, (u32) hegel_draw_int (tc, 1, MAX_ENTRIES));
  if (hegel_draw_int (tc, 0, 9) == 0)
    attr.max_entries = 0;
  if (hegel_draw_int (tc, 0, 9) == 0)
    attr.key_size = key_sizes[hegel_draw_int (tc, 0, 6)];
  if (hegel_draw_int (tc, 0, 9) == 0)
    attr.value_size = value_sizes[hegel_draw_int (tc, 0, 8)];
  attr_ok = attr.max_entries != 0 && attr.key_size == 4 && attr.value_size == IA_VALUE_SIZE;

  err = insn_array_map_ops.map_alloc_check (&attr);
  if (!attr_ok) {
    HEGEL_ASSERT_EQ (err, -EINVAL, "max_entries=%u key_size=%u value_size=%u", attr.max_entries,
                     attr.key_size, attr.value_size);
    return;
  }
  HEGEL_ASSERT_EQ (err, 0, "max_entries=%u key 4 value 16", attr.max_entries);

  n = attr.max_entries;
  map = insn_array_map_ops.map_alloc (&attr);
  HEGEL_ASSERT (map != NULL && !IS_ERR (map), "map_alloc failed for %u entries", n);
  map->ops = &insn_array_map_ops;
  ia = cast_insn_array (map);
  size = shim_last_area_size;

  HEGEL_ASSERT_EQ (shim_live_areas, 1L, "one allocation per map");
  HEGEL_ASSERT_EQ (map->max_entries, n);
  HEGEL_ASSERT_EQ (map->key_size, 4u);
  HEGEL_ASSERT_EQ (map->value_size, IA_VALUE_SIZE);
  HEGEL_ASSERT ((map->map_flags & BPF_F_RDONLY_PROG) != 0,
                "the map is not marked read-only for programs (flags %#x)", map->map_flags);
  HEGEL_ASSERT_EQ (insn_array_map_ops.map_mem_usage (map), size,
                   "map_mem_usage against the size map_alloc asked for");

  /* The jump table: after the values, inside the allocation. */
  HEGEL_ASSERT ((char *) ia->ips >= (char *) &ia->values[n],
                "the jump table starts inside the values (%u entries)", n);
  HEGEL_ASSERT ((char *) (ia->ips + n) <= (char *) ia + size,
                "the jump table ends past the allocation (%u entries, %llu bytes)", n,
                (unsigned long long) size);

  for (i = 0; i < n; i++)
    check_lookup (map, model, i);                 /* a fresh map reads as zeros */

  /* ---- operations ---- */
  n_ops = hegel_draw_int (tc, 0, MAX_OPS);
  for (op = 0; op < n_ops; op++) {
    switch (hegel_draw_int (tc, 0, 5)) {
    case 0:
    case 1:
    case 2: {                                     /* update */
      static const u64    flag_of[] = { BPF_ANY, BPF_ANY, BPF_EXIST, BPF_NOEXIST };
      u32                 idx = draw_index (tc, n);
      u64                 flags = flag_of[hegel_draw_int (tc, 0, 3)];
      struct bpf_insn_array_value *val = malloc (sizeof (*val));
      bool                bad_index;
      bool                bad_flag;
      bool                bad_value;
      long                r;

      if (!val)
        hegel_health_fail ("out of memory");
      memset (val, hegel_draw_int (tc, 0, 255), sizeof (*val));   /* the padding too */
      val->orig_off = draw_u32_edgy (tc);
      val->xlated_off = hegel_draw_int (tc, 0, 7) == 0 ? draw_u32_edgy (tc) : 0;
      val->jitted_off = hegel_draw_int (tc, 0, 7) == 0 ? draw_u32_edgy (tc) : 0;

      bad_index = idx >= n;
      bad_flag = flags == BPF_NOEXIST;
      bad_value = val->xlated_off != 0 || val->jitted_off != 0;

      r = insn_array_map_ops.map_update_elem (map, &idx, val, flags);
      if (!bad_index && !bad_flag && !bad_value) {
        HEGEL_ASSERT_EQ (r, 0L, "update index %u of %u, flags %llu", idx, n,
                         (unsigned long long) flags);
        model[idx] = val->orig_off;
      } else {
        HEGEL_ASSERT ((bad_index && r == -E2BIG) || (bad_flag && r == -EEXIST)
                      || (bad_value && r == -EINVAL),
                      "update index %u of %u, flags %llu, xlated_off %u, jitted_off %u returned %ld",
                      idx, n, (unsigned long long) flags, val->xlated_off, val->jitted_off, r);
      }
      free (val);
      break;
    }
    case 3:                                       /* lookup */
      check_lookup (map, model, draw_index (tc, n));
      break;
    case 4: {                                     /* direct value address */
      u32                 off = draw_direct_off (tc, n);
      u64                 imm = 0;
      int                 r = insn_array_map_ops.map_direct_value_addr (map, &imm, off);

      if (off % sizeof (long) == 0 && off / sizeof (long) < n) {
        HEGEL_ASSERT_EQ (r, 0, "offset %u in a table of %u slots", off, n);
        /* The verifier adds the offset itself (verifier.c: `addr += off`). */
        HEGEL_ASSERT_EQ (imm + off, (u64) (unsigned long) &ia->ips[off / sizeof (long)],
                         "offset %u: address + offset is not that slot of the jump table", off);
        HEGEL_ASSERT (imm + off + sizeof (long) <= (u64) (unsigned long) ia + size,
                      "offset %u: the slot ends past the allocation", off);
      } else {
        HEGEL_ASSERT (r < 0, "offset %u accepted for a table of %u slots", off, n);
      }
      break;
    }
    default: {                                    /* delete: never possible */
      u32                 idx = draw_index (tc, n);
      long                r = insn_array_map_ops.map_delete_elem (map, &idx);

      HEGEL_ASSERT_EQ (r, (long) -EINVAL, "delete of index %u", idx);
      break;
    }
    }
  }

  for (i = 0; i < n; i++)
    check_lookup (map, model, i);
  HEGEL_ASSERT_EQ (insn_array_map_ops.map_mem_usage (map), size, "map_mem_usage after use");

  insn_array_map_ops.map_free (map);
  HEGEL_ASSERT_EQ (shim_live_areas, 0L, "map_free released the map");
}

int main (void)
{
  hegel_run_test_n (test_map_ops, 3000);
  return 0;
}
