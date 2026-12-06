/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Shared harness for arch/mips/jazz/jazzdma.c (the R4030 VDMA page-table
** allocator).  The kernel file is #included (shim/ first on the include
** path), which also reaches its static helpers (vdma_init,
** vdma_pgtbl_init, jazz_dma_*).
**
** Two table set-ups:
**   h_init_exact ()  — vdma_init () itself: the table is a malloc of exactly
**                      VDMA_PGTBL_SIZE bytes, so ASan flags any read past
**                      entry 4095.
**   h_init_padded () — a table with spare entries after the end, so the
**                      allocator's logic can be checked separately from
**                      one-past-the-end reads. */
#ifndef JAZZ_HARNESS_H
#define JAZZ_HARNESS_H

#include "hegel_c.h"

#include "arch/mips/jazz/jazzdma.c"

#define H_ENTRIES   VDMA_PGTBL_ENTRIES
#define H_PAD       8
#define H_MAX_PADDR 0x1fffffffUL
#define H_MAX_SIZE  0x400000UL

static void h_reset_regs (void)
{
  memset (jazz_regs, 0, sizeof jazz_regs);
  jazz_bad_reg = 0;
  jazz_printk_count = 0;
  jazz_sync_calls = 0;
}

static void h_init_exact (void)
{
  h_reset_regs ();
  vdma_init ();
}

static void h_init_padded (void)
{
  h_reset_regs ();
  pgtbl = calloc (H_ENTRIES + H_PAD, sizeof (VDMA_PGTBL_ENTRY));
  if (!pgtbl)
    hegel_health_fail ("calloc of the padded page table failed");
  vdma_pgtbl_init ();
  /* pad entries look "owned" (not VDMA_PAGE_EMPTY) */
  for (int i = H_ENTRIES; i < H_ENTRIES + H_PAD; i++) {
    pgtbl[i].owner = 0;
    pgtbl[i].frame = 0;
  }
}

static void h_fini (void)
{
  free ((void *) pgtbl);
  pgtbl = NULL;
}

/* The page count vdma_alloc itself uses (for models of the rest of the
** logic): VDMA_PAGE (paddr + size) - VDMA_PAGE (paddr) + 1. */
static int h_kernel_pages (unsigned long paddr, unsigned long size)
{
  return (int) (VDMA_PAGE (paddr + size) - VDMA_PAGE (paddr) + 1);
}

/* The number of 4 KB pages [paddr, paddr + size) actually touches. */
static int h_span_pages (unsigned long paddr, unsigned long size)
{
  return (int) (VDMA_PAGE (paddr + size - 1) - VDMA_PAGE (paddr) + 1);
}

/* Lowest index starting a run of `pages` free entries among the first
** H_ENTRIES, or -1: the first-fit vdma_alloc documents. */
static int h_first_fit (int pages)
{
  int run = 0;
  for (int i = 0; i < H_ENTRIES; i++) {
    if (pgtbl[i].owner == VDMA_PAGE_EMPTY) {
      run++;
      if (run == pages)
        return i - pages + 1;
    } else {
      run = 0;
    }
  }
  return -1;
}

static int h_count_owned (void)
{
  int n = 0;
  for (int i = 0; i < H_ENTRIES; i++)
    if (pgtbl[i].owner != VDMA_PAGE_EMPTY)
      n++;
  return n;
}

static int h_count_owned_by (unsigned long laddr)
{
  int n = 0;
  for (int i = 0; i < H_ENTRIES; i++)
    if (pgtbl[i].owner == laddr)
      n++;
  return n;
}

/* Valid physical address, biased toward the interesting shapes. */
static unsigned long h_draw_paddr (hegel_testcase * tc)
{
  switch (hegel_draw_int (tc, 0, 3)) {
  case 0:  return (unsigned long) hegel_draw_int (tc, 0, 0x1ffff) << 12;   /* aligned */
  case 1:  return ((unsigned long) hegel_draw_int (tc, 0, 0x1ffff) << 12)
                  + (unsigned long) hegel_draw_int (tc, 1, 4095);
  case 2:  return H_MAX_PADDR - (unsigned long) hegel_draw_int (tc, 0, 0x10000);
  default: return (unsigned long) hegel_draw_int (tc, 0, (int) H_MAX_PADDR);
  }
}

/* Valid size (1 .. 0x400000), biased toward small, page-multiple and max. */
static unsigned long h_draw_size (hegel_testcase * tc)
{
  switch (hegel_draw_int (tc, 0, 3)) {
  case 0:  return (unsigned long) hegel_draw_int (tc, 1, 8192);
  case 1:  return (unsigned long) hegel_draw_int (tc, 1, 1024) << 12;
  case 2:  return H_MAX_SIZE - (unsigned long) hegel_draw_int (tc, 0, 4096);
  default: return (unsigned long) hegel_draw_int (tc, 1, (int) H_MAX_SIZE);
  }
}

#endif /* JAZZ_HARNESS_H */
