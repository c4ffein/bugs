/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Everything arch/loongarch/mm/mmap.c needs: a tiny mm (sorted VMA array),
** current->mm, TASK_SIZE, mmap_min_addr and vm_unmapped_area() — a model
** written from mm/vma.c's unmapped_area()/unmapped_area_topdown()
** contract (lowest / highest gap in [low_limit, high_limit], low_limit
** clamped to mmap_min_addr, gap start adjusted so that
** ((addr - align_offset) & align_mask) == 0).  The test owns the data. */
#ifndef H26_LA_PRELUDE_MMAP_H
#define H26_LA_PRELUDE_MMAP_H

#include "kbase.h"

#define MAP_SHARED 0x01
#define MAP_FIXED  0x10
#define SHMLBA     PAGE_SIZE   /* asm-generic/shmparam.h, used by loongarch */
typedef unsigned long vm_flags_t;

struct file { bool hugepages; unsigned long hmask; };
struct vm_area_struct { unsigned long vm_start, vm_end; };
struct mm_struct {
  unsigned long mmap_base;
  int nvma;
  struct vm_area_struct vma[16];   /* sorted, disjoint */
};
struct task_struct { struct mm_struct *mm; };
extern struct task_struct h26_task;
#define current (&h26_task)

extern unsigned long h26_task_size, h26_mmap_min_addr;
#define TASK_SIZE     h26_task_size
#define mmap_min_addr h26_mmap_min_addr

static inline struct vm_area_struct *find_vma (struct mm_struct *mm, unsigned long addr)
{
  for (int i = 0; i < mm->nvma; i++)
    if (mm->vma[i].vm_end > addr)
      return &mm->vma[i];
  return NULL;
}
static inline unsigned long vm_start_gap (struct vm_area_struct *v) { return v->vm_start; }

#define VM_UNMAPPED_AREA_TOPDOWN 1
struct vm_unmapped_area_info {
  unsigned long flags, length, low_limit, high_limit, align_mask, align_offset, start_gap;
};

static inline unsigned long h26_fit (unsigned long lo, unsigned long hi,
                                     struct vm_unmapped_area_info *info, bool top)
{
  /* candidate in gap [lo, hi): lowest or highest aligned address */
  if (hi < lo || hi - lo < info->length)
    return 1;  /* not page aligned: "none" */
  if (!top) {
    unsigned long a = lo + ((info->align_offset - lo) & info->align_mask);
    if (a < lo || a > hi || hi - a < info->length)
      return 1;
    return a;
  }
  unsigned long a = hi - info->length;
  a -= (a - info->align_offset) & info->align_mask;
  if (a < lo || a > hi)
    return 1;
  return a;
}

static inline unsigned long vm_unmapped_area (struct vm_unmapped_area_info *info)
{
  struct mm_struct *mm = current->mm;
  unsigned long low = info->low_limit < mmap_min_addr ? mmap_min_addr : info->low_limit;
  unsigned long high = info->high_limit;
  bool top = info->flags & VM_UNMAPPED_AREA_TOPDOWN;
  unsigned long best = 1;
  /* gaps: [0, v0.start), [v0.end, v1.start), ..., [vlast.end, ULONG_MAX) */
  for (int i = 0; i <= mm->nvma; i++) {
    unsigned long gs = i == 0 ? 0 : mm->vma[i - 1].vm_end;
    unsigned long ge = i == mm->nvma ? ~0UL : mm->vma[i].vm_start;
    if (gs < low) gs = low;
    if (ge > high) ge = high;
    unsigned long a = h26_fit (gs, ge, info, top);
    if (a & ~PAGE_MASK)
      continue;
    if (!top)
      return a;
    best = a;   /* later gaps are higher */
  }
  return (best & ~PAGE_MASK) ? (unsigned long) -ENOMEM : best;
}

static inline bool is_file_hugepages (struct file *f) { return f->hugepages; }
static inline unsigned long huge_page_mask_align (struct file *f) { return f->hmask; }

/* __virt_addr_valid / valid_phys_addr_range plumbing (compiled, not the
** focus) */
#define is_kfence_address(p) 0
#define PAGE_OFFSET 0x9000000000000000UL
extern unsigned long vm_map_base;
#define PHYSADDR(a) ((unsigned long) (a) & ((1UL << 48) - 1))
int pfn_valid (unsigned long pfn);
bool memblock_is_region_memory (phys_addr_t base, phys_addr_t size);
bool memblock_is_map_memory (phys_addr_t addr);
extern int h26_cpu_pabits;
#define cpu_pabits h26_cpu_pabits

#endif
