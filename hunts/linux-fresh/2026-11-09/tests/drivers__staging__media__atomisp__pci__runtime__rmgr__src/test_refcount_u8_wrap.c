/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Boundary: struct ia_css_rmgr_vbuf_handle.count is a u8, and
** ia_css_rmgr_refcount_retain_vbuf() increments it with no limit.  The
** property: a handle retained k times (k up to 400) is still held — its slot
** is not handed out to another buffer, and k releases are needed to free it.
** At k = 256 the count wraps to 0, the slot reads as free and the next fresh
** retain (any other buffer) takes the same slot: two owners, one slot.
** In-tree, retains of one handle come from ia_css_rmgr_acq_vbuf() on the
** non-copy-on-write vbuf_ref pool (one per acquire) and from callers of the
** exported retain; no in-tree caller is known to reach 256 references, so
** this is a contract / hardening check.  Expected red? for k >= 256. */
#include "rmgr_harness.h"

static void test_wrap (hegel_testcase *tc)
{
  rmgr_reset ();
  int k = hegel_draw_int (tc, 1, 400);
  bool via_pool = HEGEL_DRAW_BOOL ();
  char msg[96];
  snprintf (msg, sizeof (msg), "k = %d retains via %s", k, via_pool ? "acq(vbuf_ref)" : "retain");
  hegel_note (tc, msg);

  HEGEL_ASSERT (ia_css_rmgr_init () == 0, "ia_css_rmgr_init failed");

  struct ia_css_rmgr_vbuf_handle a = { .vptr = 0x1000, .count = 0, .size = 64 };
  struct ia_css_rmgr_vbuf_handle *ha = &a;
  for (int i = 0; i < k; i++) {
    if (via_pool)
      ia_css_rmgr_acq_vbuf (vbuf_ref, &ha);
    else
      ia_css_rmgr_refcount_retain_vbuf (&ha);
    HEGEL_ASSERT (ha != NULL, "retain %d failed", i);
  }
  struct ia_css_rmgr_vbuf_handle *slot_a = ha;

  /* another buffer: must get a different slot while a is held */
  struct ia_css_rmgr_vbuf_handle b = { .vptr = 0x2000, .count = 0, .size = 128 };
  struct ia_css_rmgr_vbuf_handle *hb = &b;
  ia_css_rmgr_refcount_retain_vbuf (&hb);
  HEGEL_ASSERT (hb != NULL, "retain of b failed");
  HEGEL_ASSERT (hb != slot_a, "after %d retains, a's slot was handed to another buffer", k);
  HEGEL_ASSERT (slot_a->vptr == 0x1000, "after %d retains, a's slot holds vptr 0x%x", k,
                slot_a->vptr);

  /* k - 1 releases must leave a held */
  for (int i = 0; i < k - 1; i++) {
    ia_css_rmgr_refcount_release_vbuf (&ha);
    HEGEL_ASSERT (ha == slot_a, "a freed after %d of %d releases", i + 1, k);
  }
  ia_css_rmgr_refcount_release_vbuf (&ha);
  HEGEL_ASSERT (ha == NULL, "a still held after %d releases", k);
}

int main (void)
{
  hegel_run_test_n (test_wrap, 600);
  return 0;
}
