/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    kernel/bpf/bpf_insn_array.c  valid_offsets() through
**            bpf_insn_array_init()  (the same loop shape is in
**            bpf_insn_array_ready(), _adjust(), _adjust_after_remove() and
**            bpf_prog_update_insn_ptrs())
** Property:  a map of more than INT_MAX entries, which map_alloc_check
**            accepts, is walked inside its own memory: a load whose last
**            entry is out of the program returns -EINVAL and reads nothing
**            outside the map.  (Also green: map_alloc_check refusing such a
**            map.)
** Contract:  insn_array_alloc_check() (bpf_insn_array.c:26) bounds
**            max_entries from below only, and kernel/bpf/syscall.c
**            map_create() adds no bound for this type; lookup and update take
**            a u32 index up to max_entries - 1; uapi bpf.h:7903: an orig_off
**            outside the program is refused (selftest
**            check_out_of_bounds_index: -EINVAL).
** Inputs:    none drawn: one deterministic case.  max_entries = 2^31 + 1;
**            every orig_off 0 except the last entry (index 2^31), set to 1
**            through map_update_elem; a frozen map; a program of 1
**            instruction.
** Why it may be red: the loops index values[] with `int i` against the u32
**            max_entries.  The kernel is built with wrapping signed overflow,
**            so after INT_MAX the index is INT_MIN, still below max_entries
**            as unsigned, and values[INT_MIN] is 32 GiB below the array.
** How it is observed without the memory: bpf_map_area_alloc is given a
**            reserved, never-written anonymous mapping (it reads as zeros, as
**            the kernel's zeroed area does) preceded by 40 GiB of PROT_NONE.
**            Only the header page and the last entry's page are writable; the
**            rest of the map is read-only, so nothing here can commit memory
**            by mistake: a stray write faults instead.  The read of
**            values[INT_MIN] lands in the PROT_NONE part: SIGSEGV, reported
**            by hegel-c as a crash (ASan prints the faulting frame).
** Would catch: exactly the above, in the first loop a load runs.
** Artifact risk: the kernel needs CAP_BPF and room for a 48 GiB vmalloc area
**            to create this map, so this is a large-machine, privileged-user
**            bug, not a general one.  If the address space cannot be
**            reserved the test prints SKIPPED and passes.  One execution
**            walks 2^31 entries (tens of seconds under ASan): the per-case
**            timeout is raised to 300 s and shrinking is off. */

#include <sys/mman.h>
#include <unistd.h>

#include "common.h"

#define BIG_ENTRIES   ((u32) 0x80000001u)         /* INT_MAX + 2 */
#define GUARD_BYTES   ((size_t) 40 << 30)         /* > 2^31 * sizeof (value) = 32 GiB */

static char        *big_region;
static size_t       big_total;
static size_t       big_page;

/* The map's memory: [ 40 GiB PROT_NONE ][ the map, read-only but for page 0 ]. */
static void *big_area_alloc (u64 size)
{
  size_t              map_bytes;
  char               *base;

  big_page = (size_t) sysconf (_SC_PAGESIZE);
  map_bytes = ((size_t) size + big_page - 1) & ~(big_page - 1);
  big_total = GUARD_BYTES + map_bytes;
  big_region = mmap (NULL, big_total, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE,
                     -1, 0);
  if (big_region == MAP_FAILED) {
    big_region = NULL;
    return NULL;
  }
  base = big_region + GUARD_BYTES;
  if (mprotect (base, map_bytes, PROT_READ) != 0
      || mprotect (base, big_page, PROT_READ | PROT_WRITE) != 0) {
    munmap (big_region, big_total);
    big_region = NULL;
    return NULL;
  }
  (void) madvise (base, map_bytes, MADV_NOHUGEPAGE);    /* read faults map the zero page */
  (void) madvise (big_region, big_total, MADV_DONTDUMP);
  return base;
}

static void big_area_free (void *base)
{
  if (big_region)
    munmap (big_region, big_total);
  big_region = NULL;
}

static void test_big_map (hegel_testcase *tc)
{
  const u32           last_index = BIG_ENTRIES - 1;       /* 2^31 */
  union bpf_attr      attr;
  struct bpf_map     *map;
  struct bpf_insn_array *ia;
  struct bpf_insn_array_value *last;
  struct bpf_insn_array_value *v;
  struct bpf_prog    *prog;
  char               *lo;
  size_t              span;
  int                 r;

  ia_valid_attr (&attr, BIG_ENTRIES);
  if (insn_array_map_ops.map_alloc_check (&attr) != 0) {
    hegel_note (tc, "map_alloc_check refuses max_entries > INT_MAX: the map cannot exist");
    return;
  }

  shim_area_alloc_hook = big_area_alloc;
  shim_area_free_hook = big_area_free;
  map = insn_array_map_ops.map_alloc (&attr);
  if (map == NULL || IS_ERR (map)) {
    fprintf (stderr, "SKIPPED: could not reserve %llu GiB of address space for the map\n",
             (unsigned long long) ((GUARD_BYTES + shim_last_area_size) >> 30));
    return;
  }
  map->ops = &insn_array_map_ops;
  ia = cast_insn_array (map);

  /* Make the last entry writable, then set it as userspace would. */
  last = &ia->values[last_index];
  lo = (char *) ((uintptr_t) last & ~((uintptr_t) big_page - 1));
  span = (size_t) ((char *) (last + 1) - lo);
  span = (span + big_page - 1) & ~(big_page - 1);
  if (mprotect (lo, span, PROT_READ | PROT_WRITE) != 0)
    hegel_health_fail ("mprotect of the last entry's page failed");

  HEGEL_ASSERT_EQ (ia_set_orig (map, last_index, 1), 0L, "update of the last entry, index %u",
                   last_index);
  v = ia_value (map, last_index);
  HEGEL_ASSERT (v == last && v->orig_off == 1, "the last entry does not read back as set");
  v = ia_value (map, 0);
  HEGEL_ASSERT (v != NULL && v->orig_off == 0, "entry 0 of a fresh map is not zero");
  ia_freeze (map);

  prog = prog_new (1);
  prog_fill_plain (prog);

  hegel_note (tc, "bpf_insn_array_init on 2^31 + 1 entries, the last one outside a 1-instruction "
              "program; a crash from here on is an access outside the map (PROT_NONE below it) "
              "or a write to it (read-only)");
  r = bpf_insn_array_init (map, prog);
  HEGEL_ASSERT_EQ (r, -EINVAL, "entry %u names instruction 1 of a program of 1", last_index);

  prog_free (prog);
  ia_destroy (map);
  shim_area_alloc_hook = NULL;
  shim_area_free_hook = NULL;
}

int main (void)
{
  hegel_run_options   o;

  memset (&o, 0, sizeof (o));
  o.test_cases = 1;
  o.timeout_ms = 300000;
  o.suppress_health = HEGEL_SUPPRESS_TOO_SLOW;
  o.skip_phases = HEGEL_SKIP_SHRINK;
  return hegel_run_test_with (test_big_map, &o);
}
