/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* arch_get_unmapped_area{,_topdown} (arch/loongarch/mm/mmap.c) with
** MAP_FIXED: the comment says "Even MAP_FIXED mappings must reside within
** TASK_SIZE", and shared mappings must respect the SHMLBA colour (PAGE_SIZE
** on loongarch, so any page-aligned address/offset pair is fine).
**
** Property: for a page-aligned addr and page-multiple len (do_mmap()
** guarantees both for MAP_FIXED): the result is addr when
** len <= TASK_SIZE and addr + len <= TASK_SIZE (no wrap), -ENOMEM when
** len > TASK_SIZE, -EINVAL otherwise; existing VMAs never matter; both
** directions agree. */
#include "mmap_common.h"

static void test_fixed (hegel_testcase *tc)
{
  gen_mm (tc);
  unsigned long len = hegel_draw_bool (tc)
                        ? PAGES (hegel_draw_int (tc, 1, 4096))
                        : PAGES (hegel_draw_u64 (tc, 1, (h26_task_size >> PAGE_SHIFT) + 4));
  unsigned long addr;
  switch (hegel_draw_int (tc, 0, 2)) {
  case 0: addr = PAGES (hegel_draw_u64 (tc, 0, h26_task_size >> PAGE_SHIFT)); break;
  case 1: addr = h26_task_size - len + PAGES (hegel_draw_int (tc, -2, 2)); break;
  default: addr = hegel_draw_u64 (tc, 0, UINT64_MAX) & PAGE_MASK; break;
  }
  unsigned long flags = MAP_FIXED | (hegel_draw_bool (tc) ? MAP_SHARED : 0);
  unsigned long pgoff = (unsigned long) hegel_draw_int (tc, 0, 1 << 20);
  struct file f = { false, 0 };
  struct file *fp = hegel_draw_bool (tc) ? &f : NULL;

  char note[160];
  snprintf (note, sizeof note, "task=0x%lx addr=0x%lx len=0x%lx flags=0x%lx", h26_task_size,
            addr, len, flags);
  hegel_note (tc, note);

  unsigned long up = arch_get_unmapped_area (fp, addr, len, pgoff, flags, 0);
  unsigned long down = arch_get_unmapped_area_topdown (fp, addr, len, pgoff, flags, 0);
  unsigned long want;
  if (len > h26_task_size)
    want = (unsigned long) -ENOMEM;
  else if (addr + len < addr || addr + len > h26_task_size)
    want = (unsigned long) -EINVAL;
  else
    want = addr;
  HEGEL_ASSERT (up == want, "bottom-up returned 0x%lx, expected 0x%lx", up, want);
  HEGEL_ASSERT (down == want, "top-down returned 0x%lx, expected 0x%lx", down, want);
}

int main (void)
{
  hegel_run_test_n (test_fixed, 1000);
  return 0;
}
