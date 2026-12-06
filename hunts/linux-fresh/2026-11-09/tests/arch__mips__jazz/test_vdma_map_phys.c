/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Round-trip: jazz_dma_map_phys / sync_single_* / jazz_dma_unmap_phys
** (arch/mips/jazz/jazzdma.c, jazz_dma_ops).
**
** For a list of valid (phys, size) mappings made in a drawn order:
**   - map_phys returns DMA_MAPPING_ERROR only when the table has no room
**     (first-fit, kernel page count) and with DMA_ATTR_MMIO, which it
**     rejects without touching the table;
**   - without DMA_ATTR_SKIP_CPU_SYNC, map_phys hands (phys, size) to
**     arch_sync_dma_for_device;
**   - sync_single_for_cpu / _for_device on the handle sync exactly phys
**     (they go through vdma_log2phys);
**   - unmap_phys syncs phys (unless SKIP_CPU_SYNC) and frees only that
**     mapping's entries; after unmapping everything, the table is empty. */

#include "jazz_harness.h"

#define MAX_MAPS 10

static void test_map_phys (hegel_testcase * tc)
{
  h_init_padded ();
  struct device dev = { 0 };
  const struct dma_map_ops * ops = &jazz_dma_ops;
  phys_addr_t phys[MAX_MAPS];
  size_t size[MAX_MAPS];
  dma_addr_t h[MAX_MAPS];
  unsigned long attrs[MAX_MAPS];
  int n = hegel_draw_int (tc, 1, MAX_MAPS);
  char msg[160];

  for (int i = 0; i < n; i++) {
    phys[i] = h_draw_paddr (tc);
    size[i] = h_draw_size (tc);
    attrs[i] = 0;
    if (hegel_draw_bool (tc)) attrs[i] |= DMA_ATTR_SKIP_CPU_SYNC;
    int mmio = hegel_draw_int (tc, 0, 7) == 0;
    if (mmio) attrs[i] |= DMA_ATTR_MMIO;
    enum dma_data_direction dir = (enum dma_data_direction) hegel_draw_int (tc, 0, 2);
    int pages = h_kernel_pages (phys[i], size[i]);
    int expect = mmio ? -1 : h_first_fit (pages);
    int owned_before = h_count_owned ();
    snprintf (msg, sizeof msg, "map %d: phys 0x%lx size 0x%zx attrs 0x%lx", i,
              (unsigned long) phys[i], size[i], attrs[i]);
    hegel_note (tc, msg);
    jazz_sync_calls = 0;
    h[i] = ops->map_phys (&dev, phys[i], size[i], dir, attrs[i]);
    if (expect < 0) {
      HEGEL_ASSERT (h[i] == DMA_MAPPING_ERROR, "map %d should have failed", i);
      HEGEL_ASSERT (h_count_owned () == owned_before, "failed map %d changed the table", i);
      continue;
    }
    HEGEL_ASSERT (h[i] == ((dma_addr_t) expect << 12) + (phys[i] & 0xfff),
                  "map %d handle 0x%lx, first fit is entry %d", i, (unsigned long) h[i], expect);
    if (!(attrs[i] & DMA_ATTR_SKIP_CPU_SYNC)) {
      HEGEL_ASSERT (jazz_sync_calls == 1 && jazz_sync_last_phys == phys[i]
                    && jazz_sync_last_size == size[i],
                    "map %d: device sync of (0x%lx, 0x%zx), wanted (0x%lx, 0x%zx)", i,
                    (unsigned long) jazz_sync_last_phys, jazz_sync_last_size,
                    (unsigned long) phys[i], size[i]);
    } else {
      HEGEL_ASSERT (jazz_sync_calls == 0, "map %d synced despite SKIP_CPU_SYNC", i);
    }
  }

  /* syncs on every live handle */
  for (int i = 0; i < n; i++) {
    if (h[i] == DMA_MAPPING_ERROR) continue;
    ops->sync_single_for_cpu (&dev, h[i], size[i], DMA_FROM_DEVICE);
    HEGEL_ASSERT (jazz_sync_last_phys == phys[i], "sync_for_cpu of map %d synced 0x%lx", i,
                  (unsigned long) jazz_sync_last_phys);
    ops->sync_single_for_device (&dev, h[i], size[i], DMA_TO_DEVICE);
    HEGEL_ASSERT (jazz_sync_last_phys == phys[i], "sync_for_device of map %d synced 0x%lx", i,
                  (unsigned long) jazz_sync_last_phys);
  }

  /* unmap in a drawn order */
  int order[MAX_MAPS];
  for (int i = 0; i < n; i++) order[i] = i;
  for (int i = n - 1; i > 0; i--) {
    int j = hegel_draw_int (tc, 0, i);
    int t = order[i]; order[i] = order[j]; order[j] = t;
  }
  for (int o = 0; o < n; o++) {
    int i = order[o];
    if (h[i] == DMA_MAPPING_ERROR) continue;
    int mine = h_count_owned_by ((unsigned long) h[i]);
    int before = h_count_owned ();
    jazz_sync_calls = 0;
    ops->unmap_phys (&dev, h[i], size[i], DMA_BIDIRECTIONAL, attrs[i]);
    if (!(attrs[i] & DMA_ATTR_SKIP_CPU_SYNC))
      HEGEL_ASSERT (jazz_sync_calls == 1 && jazz_sync_last_phys == phys[i],
                    "unmap of map %d synced 0x%lx, wanted 0x%lx", i,
                    (unsigned long) jazz_sync_last_phys, (unsigned long) phys[i]);
    HEGEL_ASSERT (h_count_owned_by ((unsigned long) h[i]) == 0, "unmap of map %d left entries", i);
    HEGEL_ASSERT (h_count_owned () == before - mine,
                  "unmap of map %d freed %d entries, it owned %d", i,
                  before - h_count_owned (), mine);
  }
  HEGEL_ASSERT (h_count_owned () == 0, "table not empty after unmapping everything");
  h_fini ();
}

int main (void)
{
  hegel_run_test_n (test_map_phys, 800);
  return 0;
}
