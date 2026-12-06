/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Property (mite.c, mite_init_ring_descriptors, robustness at the small
** end): mite_init_ring_descriptors(ring, s, 0) on a valid ring (built by
** mite_buf_change for 1..8 pages) returns an error or success without
** crashing or touching memory it does not own.
** (prealloc_bufsz is always a page multiple in comedi_buf.c, so mite_buf_change
** itself never asks for 0 bytes; only the direct call is checked.)
** Reading mite_init_ring_descriptors: with nbytes == 0 neither loop runs, so
** `desc` is still NULL when `desc->next = ...` executes.  nbytes == 0 is
** reachable by an exported function's documented parameter ("the size of
** the dma ring (in bytes)"); whether a driver passes 0 depends on
** ni_mio_common.c's ni_cmd_set_mite_transfer arithmetic.  Expected red
** (SIGSEGV). */
#include "drivers/comedi/drivers/mite.c"
#include "mite_fake.h"

static void test_ring_small (hegel_testcase *tc)
{
  unsigned int n_pages = (unsigned int)hegel_draw_int (tc, 1, 8);
  struct mite *mite;
  struct mite_ring *ring;
  char buf[96];
  int ret;

  mf_reset (1u << 16);
  mite = mite_attach (&mf_cdev, false);
  HEGEL_ASSERT (mite != NULL, "mite_attach failed");
  ring = mite_alloc_ring (mite);
  HEGEL_ASSERT (ring != NULL, "mite_alloc_ring failed");
  mf_buffer (n_pages);
  ret = mite_buf_change (ring, &mf_sub);
  HEGEL_ASSERT (ret == 0, "mite_buf_change failed: %d", ret);

  snprintf (buf, sizeof buf, "mite_init_ring_descriptors(nbytes = 0) on a %u-link ring", n_pages);
  hegel_note (tc, buf);
  ret = mite_init_ring_descriptors (ring, &mf_sub, 0);
  HEGEL_ASSERT (ret == 0 || ret == -ENOMEM || ret == -EINVAL, "unexpected return %d", ret);
  mite_free_ring (ring);
  mite_detach (mite);
  mf_buffer_free ();
}

int main (void)
{
  hegel_run_test_n (test_ring_small, 500);
  return 0;
}
