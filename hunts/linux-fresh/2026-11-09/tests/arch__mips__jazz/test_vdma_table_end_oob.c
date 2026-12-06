/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Robustness: vdma_alloc (arch/mips/jazz/jazzdma.c) must never read the
** page table outside its VDMA_PGTBL_ENTRIES entries.
**
** The table comes from vdma_init () itself (shimmed __get_free_pages =
** malloc of exactly 32 KB), so ASan reports any read of pgtbl[4096].
** Two scans in vdma_alloc test the entry before the bound:
**   while (pgtbl[first].owner != VDMA_PAGE_EMPTY && first < VDMA_PGTBL_ENTRIES)
**   while (pgtbl[last].owner == VDMA_PAGE_EMPTY && last - first < pages)
** The first reads pgtbl[4096] whenever the scan runs over an owned last
** entry; the second whenever a candidate run ends exactly at the table end.
**
** The case is a drawn sequence of allocations (and some frees); the
** results are also checked against first-fit, so the test is meaningful
** beyond ASan. */

#include "jazz_harness.h"

#define MAX_OPS  40
#define MAX_LIVE 40

/* free entries after the last owned one */
static int trailing_free (void)
{
  int n = 0;
  for (int i = H_ENTRIES - 1; i >= 0 && pgtbl[i].owner == VDMA_PAGE_EMPTY; i--)
    n++;
  return n;
}

static void test_alloc_sequence (hegel_testcase * tc)
{
  h_init_exact ();
  unsigned long live[MAX_LIVE];
  int n = 0;
  int ops = hegel_draw_int (tc, 1, MAX_OPS);
  char msg[160];

  for (int op = 0; op < ops; op++) {
    if (n > 0 && hegel_draw_int (tc, 0, 4) == 0) {
      int k = hegel_draw_int (tc, 0, n - 1);
      snprintf (msg, sizeof msg, "op %d: vdma_free (0x%lx)", op, live[k]);
      hegel_note (tc, msg);
      HEGEL_ASSERT (vdma_free (live[k]) == 0, "vdma_free of a live mapping failed");
      live[k] = live[--n];
      continue;
    }
    unsigned long paddr, size;
    int tail = trailing_free ();
    if (tail >= 1 && tail <= 1025 && hegel_draw_bool (tc)) {
      /* exactly fill the free tail of the table: an aligned paddr makes
      ** the kernel's page count size / 4096 + 1 */
      paddr = (unsigned long) hegel_draw_int (tc, 0, 0x1fbff) << 12;
      size = tail == 1 ? (unsigned long) hegel_draw_int (tc, 1, 4095)
                       : (unsigned long) (tail - 1) << 12;
    } else {
      paddr = h_draw_paddr (tc);
      size = h_draw_size (tc);
    }
    int pages = h_kernel_pages (paddr, size);
    int expect = h_first_fit (pages);
    snprintf (msg, sizeof msg, "op %d: vdma_alloc (0x%lx, 0x%lx), %d pages, first fit %d",
              op, paddr, size, pages, expect);
    hegel_note (tc, msg);
    unsigned long laddr = vdma_alloc (paddr, size);
    if (expect < 0) {
      HEGEL_ASSERT (laddr == DMA_MAPPING_ERROR, "vdma_alloc succeeded with no room");
    } else {
      HEGEL_ASSERT (laddr == ((unsigned long) expect << 12) + (paddr & 0xfff),
                    "vdma_alloc returned 0x%lx, first fit is entry %d", laddr, expect);
      if (n < MAX_LIVE)
        live[n++] = laddr;
    }
  }
  h_fini ();
}

int main (void)
{
  hegel_run_test_n (test_alloc_sequence, 1000);
  return 0;
}
