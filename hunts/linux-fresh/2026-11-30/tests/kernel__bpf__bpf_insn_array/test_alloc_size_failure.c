/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    kernel/bpf/bpf_insn_array.c  insn_array_alloc_size() through
**            insn_array_mem_usage(); insn_array_alloc(), insn_array_free()
** Property:  (1) for every u32 max_entries the map's size is the header plus
**            max_entries values plus max_entries jump-table slots, computed
**            without wrapping; (2) when the one allocation fails, map_alloc
**            returns ERR_PTR(-ENOMEM), never NULL, with nothing left
**            allocated, and the failure is not sticky; a map that was
**            allocated can be written up to its last entry and its last
**            jump-table slot, and map_free releases all of it.
** Contract:  bpf_insn_array.c:18-24 and :53 (header, values[], then ips[]);
**            insn_array_alloc_check() puts no upper bound on max_entries, so
**            every u32 reaches the size computation; caller
**            kernel/bpf/syscall.c:1553 map_create() tests the result with
**            IS_ERR() only (a NULL would be dereferenced); the size is what
**            bpf_map_area_alloc() is asked for and what map_mem_usage
**            reports to fdinfo and memcg accounting.
** Inputs:    (1) max_entries: powers of two +-2, the top of u32, small, any.
**            (2) 1..256 entries, the allocation failing or not (drawn before
**            the call).
** Model:     (1) the same sum in unsigned __int128.
** Would catch: a u32 product (wraps from 2^32 / 24 entries on: a short
**            allocation); a size that forgets the jump table (ASan on the
**            load's write of the last slot); NULL instead of an error
**            pointer; an allocation leaked on the failure path.
** Artifact risk: none known.  mem_usage is called on a bare struct bpf_map:
**            the function only reads max_entries. */

#include "common.h"

static void test_size (hegel_testcase *tc)
{
  struct bpf_map      m;
  unsigned __int128   want;
  u64                 got;
  u32                 n;

  switch (hegel_draw_int (tc, 0, 5)) {
  case 0:
    n = UINT32_MAX - (u32) hegel_draw_int (tc, 0, 3);
    break;
  case 1:
  case 2:
    n = 1u << hegel_draw_int (tc, 0, 31);
    n += (u32) hegel_draw_int (tc, -2, 2);        /* u32 arithmetic: 2^k - 2 .. 2^k + 2 */
    break;
  case 3:
    n = (u32) hegel_draw_int (tc, 0, 4096);
    break;
  default:
    n = (u32) hegel_draw_u64 (tc, 0, UINT32_MAX);
    break;
  }

  memset (&m, 0, sizeof (m));
  m.map_type = BPF_MAP_TYPE_INSN_ARRAY;
  m.key_size = 4;
  m.value_size = IA_VALUE_SIZE;
  m.max_entries = n;

  got = insn_array_map_ops.map_mem_usage (&m);
  want = (unsigned __int128) sizeof (struct bpf_insn_array)
       + (unsigned __int128) n * (sizeof (struct bpf_insn_array_value) + sizeof (long));
  HEGEL_ASSERT (want <= UINT64_MAX, "the model overflowed u64 for max_entries=%u", n);
  HEGEL_ASSERT_EQ (got, (u64) want, "max_entries=%u", n);
}

static void test_alloc_failure (hegel_testcase *tc)
{
  u32                 n = (u32) hegel_draw_int (tc, 1, 256);
  bool                fail = hegel_draw_bool (tc);
  union bpf_attr      attr;
  struct bpf_map     *map;
  struct bpf_prog    *prog;
  u32                 e;

  shim_live_areas = 0;
  shim_area_requests = 0;
  ia_valid_attr (&attr, n);
  HEGEL_ASSERT_EQ (insn_array_map_ops.map_alloc_check (&attr), 0, "%u entries", n);

  shim_fail_next_area = fail;
  map = insn_array_map_ops.map_alloc (&attr);
  HEGEL_ASSERT_EQ (shim_area_requests, 1L, "map_alloc makes one allocation");
  HEGEL_ASSERT_GE (shim_last_area_size,
                   (u64) sizeof (struct bpf_insn_array) + (u64) n * (IA_VALUE_SIZE + sizeof (long)),
                   "%u entries", n);

  if (fail) {
    HEGEL_ASSERT (map != NULL, "map_alloc returned NULL, which map_create() takes for a map");
    HEGEL_ASSERT (IS_ERR (map), "map_alloc returned a map although its allocation failed");
    HEGEL_ASSERT_EQ (PTR_ERR (map), (long) -ENOMEM);
    HEGEL_ASSERT_EQ (shim_live_areas, 0L, "after a failed map_alloc");

    map = insn_array_map_ops.map_alloc (&attr);   /* memory is back */
  }
  HEGEL_ASSERT (map != NULL && !IS_ERR (map), "map_alloc failed for %u entries", n);
  HEGEL_ASSERT_EQ (shim_live_areas, 1L);
  map->ops = &insn_array_map_ops;

  /* Use all of it: every value, then a load, which writes every jump-table
  ** slot.  The allocation is exactly what map_alloc asked for. */
  for (e = 0; e < n; e++)
    HEGEL_ASSERT_EQ (ia_set_orig (map, e, 0), 0L, "update of entry %u of %u", e, n);
  ia_freeze (map);
  prog = prog_new (1);
  prog_fill_plain (prog);
  HEGEL_ASSERT_EQ (bpf_insn_array_init (map, prog), 0, "frozen map, every offset 0, program of 1");
  HEGEL_ASSERT_EQ (bpf_insn_array_ready (map), -EFAULT, "no JIT ran");

  insn_array_map_ops.map_free (map);
  HEGEL_ASSERT_EQ (shim_live_areas, 0L, "after map_free");
  prog_free (prog);
}

int main (void)
{
  int                 failed = 0;

  failed |= hegel_run_test_result_n (test_size, 3000);
  failed |= hegel_run_test_result_n (test_alloc_failure, 1000);
  return failed ? 1 : 0;
}
