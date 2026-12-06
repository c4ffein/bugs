/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* valid_mmap_phys_addr_range (arch/loongarch/mm/mmap.c): "Do not allow
** /dev/mem mappings beyond the supported physical range."
**
** cpu_pabits is CPUCFG1.PALEN, which is the number of physical address
** bits minus one (cf. DIRECT_MAP_PHYSMEM_END = 2^(cpu_pabits + 1) - 1 in
** asm/pgtable.h), so the supported range is [0, 2^(cpu_pabits + 1)).
**
** Property (contract): for pfn below 2^(64 - PAGE_SHIFT) (the pgoff domain
** of mmap) and 1 <= size <= 2^44, the function returns 1 iff the byte
** range [pfn << PAGE_SHIFT, (pfn << PAGE_SHIFT) + size) lies entirely in
** the supported range.  Two asserts, two bugs:
**  - BOUNDARY: a range ending exactly at the top, end == 2^(pabits+1), is
**    in range but the check tests the exclusive end, whose bit pabits+1 is
**    set (off by one: the last page of the physical space is refused);
**  - WRAP: start + size overflowing 2^64 wraps to a small end and is
**    accepted although the start is far outside.  (drivers/char/mem.c's
**    mmap_mem rejects wrapping ranges itself before calling this, so this
**    one is a contract violation of the helper, not a reachable one.) */
#include "mmap_common.h"

static void test_phys (hegel_testcase *tc)
{
  h26_cpu_pabits = hegel_draw_int (tc, 31, 47);
  unsigned long long top = 1ULL << (h26_cpu_pabits + 1);
  unsigned long size = hegel_draw_bool (tc) ? PAGES (hegel_draw_int (tc, 1, 64))
                                            : hegel_draw_u64 (tc, 1, 1ULL << 44);
  unsigned long pfn;
  switch (hegel_draw_int (tc, 0, 3)) {
  case 0:   /* ends exactly at the top, or a few pages around it */
    pfn = (unsigned long) ((top - PAGES (hegel_draw_int (tc, 1, 4))) >> PAGE_SHIFT);
    if (hegel_draw_bool (tc))
      size = (unsigned long) (top - ((unsigned long long) pfn << PAGE_SHIFT));
    break;
  case 1:   /* near 2^64: start + size may wrap */
    pfn = ((~0UL) >> PAGE_SHIFT) - (unsigned long) hegel_draw_int (tc, 0, 64);
    break;
  case 2:
    pfn = (unsigned long) hegel_draw_u64 (tc, 0, top >> PAGE_SHIFT);
    break;
  default:
    pfn = (unsigned long) hegel_draw_u64 (tc, 0, (~0UL) >> PAGE_SHIFT);
    break;
  }
  unsigned __int128 start = (unsigned __int128) pfn << PAGE_SHIFT;
  unsigned __int128 end = start + size;
  bool want = end <= top;

  char note[128];
  snprintf (note, sizeof note, "pabits=%d pfn=0x%lx size=0x%lx", h26_cpu_pabits, pfn, size);
  hegel_note (tc, note);

  int got = valid_mmap_phys_addr_range (pfn, size);
  if (end == top)
    HEGEL_ASSERT (got == want, "BOUNDARY: range ending at 2^%d refused", h26_cpu_pabits + 1);
  else if (end > ((unsigned __int128) 1 << 64))
    HEGEL_ASSERT (got == want, "WRAP: range [0x%lx<<%d, +0x%lx) wraps past 2^64, accepted",
                  pfn, PAGE_SHIFT, size);
  else
    HEGEL_ASSERT (got == want, "got %d, expected %d", got, want);
}

int main (void)
{
  hegel_run_test_n (test_phys, 1000);
  return 0;
}
