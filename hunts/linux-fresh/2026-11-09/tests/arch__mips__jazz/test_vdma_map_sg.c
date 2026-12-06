/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Contract: jazz_dma_map_sg / jazz_dma_unmap_sg (arch/mips/jazz/jazzdma.c,
** the .map_sg / .unmap_sg of jazz_dma_ops).
**
** - Success (returns nents): every entry's dma_address maps back to its
**   physical range through vdma_log2phys, sg_dma_len == length, and
**   jazz_dma_unmap_sg with the same list returns the table to empty.
** - Failure (returns < 0): nothing stays mapped.  The DMA core never calls
**   unmap_sg after a failed map_sg (dma_map_sg_attrs returns 0 /
**   dma_map_sgtable an error), so entries mapped before the failing one
**   must be released by map_sg itself — as dma_direct_map_sg does with
**   dma_direct_unmap_sg (kernel/dma/direct.c, out_unmap).  jazz_dma_map_sg
**   returns -EIO without unmapping: expected red.
**
** Entries fail either because one is invalid (length > 4 MB, which
** vdma_alloc rejects) or because the table runs out. */

#include "jazz_harness.h"

#define MAX_NENTS 12

static void test_map_sg (hegel_testcase * tc)
{
  h_init_padded ();
  struct device dev = { 0 };
  struct scatterlist sg[MAX_NENTS];
  memset (sg, 0, sizeof sg);
  int nents = hegel_draw_int (tc, 1, MAX_NENTS);
  int bad = hegel_draw_bool (tc) ? hegel_draw_int (tc, 0, nents - 1) : -1;
  char msg[160];

  for (int i = 0; i < nents; i++) {
    sg[i].phys = h_draw_paddr (tc);
    if (i == bad)
      sg[i].length = (unsigned int) (H_MAX_SIZE + 1 + (unsigned long) hegel_draw_int (tc, 0, 4096));
    else
      sg[i].length = (unsigned int) h_draw_size (tc);
    snprintf (msg, sizeof msg, "sg[%d]: phys 0x%lx length 0x%x%s", i,
              (unsigned long) sg[i].phys, sg[i].length, i == bad ? " (invalid)" : "");
    hegel_note (tc, msg);
  }
  unsigned long attrs = hegel_draw_bool (tc) ? DMA_ATTR_SKIP_CPU_SYNC : 0;
  enum dma_data_direction dir = (enum dma_data_direction) hegel_draw_int (tc, 0, 2);

  int r = jazz_dma_ops.map_sg (&dev, sg, nents, dir, attrs);
  snprintf (msg, sizeof msg, "map_sg returned %d", r);
  hegel_note (tc, msg);

  if (r < 0) {
    int owned = h_count_owned ();
    HEGEL_ASSERT (owned == 0,
                  "map_sg failed (%d) but left %d page-table entries mapped", r, owned);
  } else {
    HEGEL_ASSERT (r == nents, "map_sg returned %d for %d entries", r, nents);
    HEGEL_ASSERT (bad < 0, "map_sg accepted an entry longer than 4 MB");
    for (int i = 0; i < nents; i++) {
      HEGEL_ASSERT (sg_dma_len (&sg[i]) == sg[i].length, "sg[%d] dma_length %u != %u", i,
                    sg_dma_len (&sg[i]), sg[i].length);
      unsigned long last = sg[i].length - 1;
      HEGEL_ASSERT (vdma_log2phys (sg[i].dma_address) == sg[i].phys,
                    "sg[%d] start does not map back", i);
      HEGEL_ASSERT (vdma_log2phys (sg[i].dma_address + last) == sg[i].phys + last,
                    "sg[%d] last byte does not map back", i);
    }
    jazz_dma_ops.unmap_sg (&dev, sg, nents, dir, attrs);
    int owned = h_count_owned ();
    HEGEL_ASSERT (owned == 0, "unmap_sg of the whole list left %d entries mapped", owned);
  }
  h_fini ();
}

int main (void)
{
  hegel_run_test_n (test_map_sg, 1000);
  return 0;
}
