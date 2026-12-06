/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Contract: vdma_alloc (arch/mips/jazz/jazzdma.c) maps [paddr, paddr+size)
** with as many page-table entries as the range touches, so the table's
** 4096 entries hold 16 MB of mappings.
**
** The kernel computes
**   pages = VDMA_PAGE (paddr + size) - VDMA_PAGE (paddr) + 1
** which treats the exclusive end paddr + size as part of the range: when
** paddr + size is page-aligned (e.g. paddr = 0, size = 4096) one extra entry
** is taken.  Two runs:
**   1. exact count: a single allocation owns exactly the touched pages;
**   2. capacity: four aligned 4 MB allocations (exactly 4096 pages) all fit
**      in an empty table.
** Both are expected red if the over-count is real.  Padded table, so the
** one-past-the-end reads of test_vdma_table_end_oob don't interfere. */

#include "jazz_harness.h"

static void test_exact_count (hegel_testcase * tc)
{
  h_init_padded ();
  unsigned long paddr = h_draw_paddr (tc);
  unsigned long size = h_draw_size (tc);
  char msg[128];
  snprintf (msg, sizeof msg, "vdma_alloc (0x%lx, 0x%lx)", paddr, size);
  hegel_note (tc, msg);
  unsigned long laddr = vdma_alloc (paddr, size);
  HEGEL_ASSERT (laddr != DMA_MAPPING_ERROR, "allocation in an empty table failed");
  int owned = h_count_owned_by (laddr);
  int want = h_span_pages (paddr, size);
  HEGEL_ASSERT (owned == want,
                "[0x%lx, 0x%lx) touches %d pages but vdma_alloc took %d entries",
                paddr, paddr + size, want, owned);
  h_fini ();
}

static void test_capacity (hegel_testcase * tc)
{
  h_init_padded ();
  /* k aligned chunks whose page counts sum to exactly VDMA_PGTBL_ENTRIES */
  int k = hegel_draw_int (tc, 4, 16);
  int left = H_ENTRIES;
  char msg[128];
  for (int i = 0; i < k; i++) {
    int remaining = k - i;
    int lo = left - 1024 * (remaining - 1);
    if (lo < 1) lo = 1;
    int hi = left - (remaining - 1);
    if (hi > 1024) hi = 1024;
    hegel_assume (tc, lo <= hi);
    int pages = i == k - 1 ? left : hegel_draw_int (tc, lo, hi);
    hegel_assume (tc, pages >= 1 && pages <= 1024);
    left -= pages;
    unsigned long paddr = (unsigned long) hegel_draw_int (tc, 0, 0x1fbff) << 12;
    unsigned long size = (unsigned long) pages << 12;
    snprintf (msg, sizeof msg, "chunk %d: vdma_alloc (0x%lx, 0x%lx), %d pages", i, paddr,
              size, pages);
    hegel_note (tc, msg);
    unsigned long laddr = vdma_alloc (paddr, size);
    HEGEL_ASSERT (laddr != DMA_MAPPING_ERROR,
                  "chunk %d of %d (%d pages) failed; the chunks total exactly %d pages",
                  i, k, pages, H_ENTRIES);
  }
  h_fini ();
}

int main (void)
{
  int fail = 0;
  fail |= hegel_run_test_result_n (test_exact_count, 500);
  fail |= hegel_run_test_result_n (test_capacity, 300);
  return fail;
}
