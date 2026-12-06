/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Robustness: vdma_free (arch/mips/jazz/jazzdma.c, exported) rejects an
** address that is not a live mapping ("trying to free other's dma pages",
** returns -1).  That should hold for any address, including those whose
** page index lies outside the 4096-entry table — DMA_MAPPING_ERROR above
** all, the value vdma_alloc returns on failure.  vdma_free indexes
**   pgtbl[laddr >> 12]
** before any bound check, so such an address reads outside the table
** (ASan; exact-size table from vdma_init).  Expected red.
**
** The test first makes a few valid mappings, then frees one drawn
** out-of-range address, and checks -1 and an unchanged table. */

#include "jazz_harness.h"

static void test_free_out_of_range (hegel_testcase * tc)
{
  h_init_exact ();
  int n = hegel_draw_int (tc, 0, 3);
  for (int i = 0; i < n; i++)
    (void) vdma_alloc (h_draw_paddr (tc), h_draw_size (tc));
  int owned = h_count_owned ();

  unsigned long laddr;
  switch (hegel_draw_int (tc, 0, 2)) {
  case 0:  laddr = (unsigned long) DMA_MAPPING_ERROR; break;
  case 1:  laddr = 0xffffffffUL; break;  /* DMA_MAPPING_ERROR on 32-bit MIPS */
  default: laddr = ((unsigned long) VDMA_PGTBL_ENTRIES << 12)
                   + (unsigned long) hegel_draw_u64 (tc, 0, 0xefffffffUL);
  }
  char msg[96];
  snprintf (msg, sizeof msg, "vdma_free (0x%lx), %d entries owned", laddr, owned);
  hegel_note (tc, msg);
  int r = vdma_free (laddr);
  HEGEL_ASSERT (r == -1, "vdma_free (0x%lx) outside the table returned %d", laddr, r);
  HEGEL_ASSERT (h_count_owned () == owned, "vdma_free (0x%lx) changed the table", laddr);
  h_fini ();
}

int main (void)
{
  hegel_run_test_n (test_free_out_of_range, 300);
  return 0;
}
