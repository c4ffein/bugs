/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shared harness for the mmap.c tests: compiles arch/loongarch/mm/mmap.c
** here and supplies the mm model's globals and a generator. */
#ifndef H26_LA_MMAP_COMMON_H
#define H26_LA_MMAP_COMMON_H

#include "prelude_mmap.h"
#include "arch/loongarch/mm/mmap.c"

static struct mm_struct the_mm;
struct task_struct h26_task = { &the_mm };
unsigned long h26_task_size = 1UL << 47;
unsigned long h26_mmap_min_addr = 65536;   /* CONFIG_DEFAULT_MMAP_MIN_ADDR */
unsigned long vm_map_base;
int h26_cpu_pabits = 47;
int pfn_valid (unsigned long pfn) { return 1; }
bool memblock_is_region_memory (phys_addr_t base, phys_addr_t size) { return true; }
bool memblock_is_map_memory (phys_addr_t addr) { return true; }

#define PAGES(n) ((unsigned long) (n) << PAGE_SHIFT)

/* An address space: TASK_SIZE of 2^39 / 2^47 / 2^48, mmap_base in its
** upper part, up to 8 page-aligned disjoint VMAs below TASK_SIZE. */
static void gen_mm (hegel_testcase *tc)
{
  static const int vabits[] = { 39, 47, 48 };
  h26_task_size = 1UL << vabits[hegel_draw_int (tc, 0, 2)];
  memset (&the_mm, 0, sizeof the_mm);
  unsigned long top_pages = h26_task_size >> PAGE_SHIFT;
  the_mm.mmap_base = PAGES (hegel_draw_u64 (tc, top_pages / 3, top_pages - 1));
  int n = hegel_draw_int (tc, 0, 8);
  unsigned long cur = h26_mmap_min_addr;   /* nothing mapped below it */
  for (int i = 0; i < n; i++) {
    /* small gaps most of the time so that hints collide with VMAs */
    unsigned long gap = hegel_draw_bool (tc)
                          ? PAGES (hegel_draw_int (tc, 0, 64))
                          : PAGES (hegel_draw_u64 (tc, 0, top_pages / 8));
    unsigned long size = PAGES (hegel_draw_int (tc, 1, 4096));
    if (cur + gap >= h26_task_size || h26_task_size - (cur + gap) <= size)
      break;
    the_mm.vma[the_mm.nvma].vm_start = cur + gap;
    the_mm.vma[the_mm.nvma].vm_end = cur + gap + size;
    cur += gap + size;
    the_mm.nvma++;
  }
}

static bool overlaps_vma (unsigned long a, unsigned long len)
{
  for (int i = 0; i < the_mm.nvma; i++)
    if (a < the_mm.vma[i].vm_end && the_mm.vma[i].vm_start < a + len)
      return true;
  return false;
}

/* do_mmap()'s round_hint_to_min (mm/mmap.c): what the arch hook actually
** receives as a hint for a non-MAP_FIXED mapping. */
static unsigned long round_hint (unsigned long hint)
{
  hint &= PAGE_MASK;
  if (hint && hint < h26_mmap_min_addr)
    return PAGE_ALIGN (h26_mmap_min_addr);
  return hint;
}

#endif
