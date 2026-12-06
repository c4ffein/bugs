/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (mite.c, mite_buf_change + mite_init_ring_descriptors): for an
** async buffer of N pages, mite_buf_change builds an N-link ring covering
** the whole buffer; re-initialising it for any 1 <= nbytes <= N pages:
**   - succeeds, and fails with -ENOMEM (ring untouched) above N pages;
**   - uses L = ceil(nbytes / PAGE_SIZE) links whose counts sum to exactly
**     nbytes, every count in 1..PAGE_SIZE, all full pages but the last;
**   - link i points at page i's bus address;
**   - links 0..L-2 chain to the next descriptor and link L-1 points back to
**     the head (a closed ring of exactly L links). */
#include "drivers/comedi/drivers/mite.c"
#include "mite_fake.h"

static void check_ring (struct mite_ring *ring, unsigned int nbytes, const char *what)
{
  unsigned int L = (unsigned int)((nbytes + PAGE_SIZE - 1) / PAGE_SIZE), i;
  u64 sum = 0;

  for (i = 0; i < L; i++) {
    struct mite_dma_desc *desc = &ring->descs[i];
    u32 cnt = le32_to_cpu (desc->count);
    u32 next = le32_to_cpu (desc->next);
    u32 want_next = (u32)(ring->dma_addr + (i + 1 < L ? (i + 1) * sizeof (*desc) : 0));

    HEGEL_ASSERT (cnt >= 1 && cnt <= PAGE_SIZE, "%s: link %u count %u", what, i, cnt);
    HEGEL_ASSERT (i + 1 == L || cnt == PAGE_SIZE, "%s: inner link %u not a full page (%u)",
                  what, i, cnt);
    HEGEL_ASSERT (le32_to_cpu (desc->addr) == (u32)mf_async.buf_map->page_list[i].dma_addr,
                  "%s: link %u addr 0x%08x, page is 0x%08x", what, i,
                  le32_to_cpu (desc->addr), (u32)mf_async.buf_map->page_list[i].dma_addr);
    HEGEL_ASSERT (next == want_next, "%s: link %u of %u next 0x%08x, expected 0x%08x", what, i,
                  L, next, want_next);
    sum += cnt;
  }
  HEGEL_ASSERT (sum == nbytes, "%s: links cover %llu bytes, expected %u", what,
                (unsigned long long)sum, nbytes);
}

static void test_ring_descs (hegel_testcase *tc)
{
  unsigned int n_pages = (unsigned int)hegel_draw_int (tc, 1, 64);
  unsigned int total, nbytes;
  struct mite *mite;
  struct mite_ring *ring;
  char buf[96];
  int ret;

  mf_reset (1u << 16);   /* one DMA channel */
  mite = mite_attach (&mf_cdev, false);
  HEGEL_ASSERT (mite != NULL, "mite_attach failed");
  ring = mite_alloc_ring (mite);
  HEGEL_ASSERT (ring != NULL, "mite_alloc_ring failed");
  mf_buffer (n_pages);
  total = n_pages << PAGE_SHIFT;
  if (hegel_draw_int (tc, 0, 9) == 0)
    nbytes = (unsigned int)hegel_draw_int (tc, (int)total + 1, (int)total + 3 * (int)PAGE_SIZE);
  else
    nbytes = (unsigned int)hegel_draw_int (tc, 1, (int)total);
  snprintf (buf, sizeof buf, "buffer %u pages, re-init to %u bytes", n_pages, nbytes);
  hegel_note (tc, buf);

  ret = mite_buf_change (ring, &mf_sub);
  HEGEL_ASSERT (ret == 0, "mite_buf_change failed: %d", ret);
  HEGEL_ASSERT (ring->n_links == n_pages, "ring has %u links for %u pages", ring->n_links, n_pages);
  check_ring (ring, total, "after mite_buf_change");

  ret = mite_init_ring_descriptors (ring, &mf_sub, nbytes);
  if (nbytes > total) {
    HEGEL_ASSERT (ret == -ENOMEM, "init for %u bytes > %u returned %d", nbytes, total, ret);
    check_ring (ring, total, "after a refused re-init");
  } else {
    HEGEL_ASSERT (ret == 0, "init for %u bytes returned %d", nbytes, ret);
    check_ring (ring, nbytes, "after re-init");
  }
  mite_free_ring (ring);
  mite_detach (mite);
  mf_buffer_free ();
}

int main (void)
{
  hegel_run_test_n (test_ring_descs, 1000);
  return 0;
}
