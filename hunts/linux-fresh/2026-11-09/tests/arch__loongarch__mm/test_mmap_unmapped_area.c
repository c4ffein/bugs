/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* arch_get_unmapped_area / arch_get_unmapped_area_topdown
** (arch/loongarch/mm/mmap.c), non-MAP_FIXED, over a model address space.
**
** Inputs are what do_mmap()/hugetlbfs hand the hook: len page aligned and
** nonzero, the hint passed through round_hint_to_min (and, for hugetlb
** files, rounded up to the huge page size as hugetlbfs does), pgoff of a
** hugetlb file huge-page aligned.
**
** Properties of a successful result r (the same checks the generic
** generic_get_unmapped_area() and __get_unmapped_area() make):
**  - r is page aligned and r >= mmap_min_addr;
**  - [r, r + len) lies below TASK_SIZE without wrapping;
**  - [r, r + len) overlaps no existing VMA;
**  - for a hugetlb file, (r - (pgoff << PAGE_SHIFT)) is huge-page aligned;
**  - a usable hint (nonzero, [hint, hint + len) below TASK_SIZE and free)
**    is returned as is.
** A failure is -ENOMEM and only -ENOMEM; len > TASK_SIZE always fails. */
#include "mmap_common.h"

#define HPAGE_SIZE_16K (1UL << 25)   /* loongarch HPAGE_SHIFT with 16K pages */

static void test_unmapped (hegel_testcase *tc)
{
  gen_mm (tc);
  bool big = hegel_draw_int (tc, 0, 9) == 0;
  unsigned long len = big ? PAGES (hegel_draw_u64 (tc, 1, (h26_task_size >> PAGE_SHIFT) + 16))
                          : PAGES (hegel_draw_int (tc, 1, 4096));
  int fkind = hegel_draw_int (tc, 0, 2);   /* 0 anon, 1 file, 2 hugetlb file */
  struct file f = { fkind == 2, (HPAGE_SIZE_16K - 1) & PAGE_MASK };
  unsigned long flags = hegel_draw_bool (tc) ? MAP_SHARED : 0;
  unsigned long pgoff = (unsigned long) hegel_draw_int (tc, 0, 1 << 20);
  if (fkind == 2) {
    pgoff &= ~((HPAGE_SIZE_16K >> PAGE_SHIFT) - 1);
    len = (len + HPAGE_SIZE_16K - 1) & ~(HPAGE_SIZE_16K - 1);
  }
  int hk = hegel_draw_int (tc, 0, 3);
  unsigned long hint;
  if (hk == 0)
    hint = 0;
  else if (hk == 1 && the_mm.nvma)   /* around an existing VMA */
    hint = the_mm.vma[hegel_draw_int (tc, 0, the_mm.nvma - 1)].vm_start
           + PAGES (hegel_draw_int (tc, -8, 8));
  else if (hk == 2)
    hint = hegel_draw_u64 (tc, 0, h26_task_size);
  else
    hint = hegel_draw_u64 (tc, 0, UINT64_MAX);
  hint = round_hint (hint);
  if (fkind == 2 && hint)
    hint = (hint + HPAGE_SIZE_16K - 1) & ~(HPAGE_SIZE_16K - 1);
  bool topdown = hegel_draw_bool (tc);

  char note[200];
  snprintf (note, sizeof note,
            "task=0x%lx base=0x%lx nvma=%d len=0x%lx file=%d shared=%d pgoff=0x%lx hint=0x%lx %s",
            h26_task_size, the_mm.mmap_base, the_mm.nvma, len, fkind, (int) (flags & 1), pgoff,
            hint, topdown ? "topdown" : "bottomup");
  hegel_note (tc, note);

  struct file *fp = fkind ? &f : NULL;
  unsigned long r = topdown ? arch_get_unmapped_area_topdown (fp, hint, len, pgoff, flags, 0)
                            : arch_get_unmapped_area (fp, hint, len, pgoff, flags, 0);

  if (r >= (unsigned long) -4095) {
    HEGEL_ASSERT (r == (unsigned long) -ENOMEM, "error %ld, expected -ENOMEM", (long) r);
    bool hint_usable = hint && hint <= h26_task_size - len && len <= h26_task_size
                       && !overlaps_vma (hint, len);
    HEGEL_ASSERT (!hint_usable, "ENOMEM although the hint 0x%lx was free", hint);
    return;
  }
  HEGEL_ASSERT (len <= h26_task_size, "len 0x%lx > TASK_SIZE succeeded at 0x%lx", len, r);
  HEGEL_ASSERT ((r & ~PAGE_MASK) == 0, "result 0x%lx not page aligned", r);
  HEGEL_ASSERT (r >= h26_mmap_min_addr, "result 0x%lx below mmap_min_addr", r);
  HEGEL_ASSERT (r + len >= r && r + len <= h26_task_size,
                "[0x%lx, +0x%lx) not below TASK_SIZE", r, len);
  HEGEL_ASSERT (!overlaps_vma (r, len), "[0x%lx, +0x%lx) overlaps a VMA", r, len);
  if (fkind == 2)
    HEGEL_ASSERT (((r - (pgoff << PAGE_SHIFT)) & (HPAGE_SIZE_16K - 1)) == 0,
                  "hugetlb result 0x%lx not huge aligned for pgoff 0x%lx", r, pgoff);
  if (hint && hint <= h26_task_size - len && !overlaps_vma (hint, len))
    HEGEL_ASSERT (r == hint, "free hint 0x%lx ignored, got 0x%lx", hint, r);
}

int main (void)
{
  hegel_run_test_n (test_unmapped, 2000);
  return 0;
}
