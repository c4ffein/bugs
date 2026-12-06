/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Robustness: what ia_css_rmgr_acq_vbuf() does when handle_table (1000
** slots, shared by all pools) is full.
**
** On the copy-on-write pools (vbuf_write, hmm_buffer_pool) the acquire path
** first hmm_alloc()s a buffer into a local handle, then calls
** ia_css_rmgr_refcount_retain_vbuf(), which finds no free slot and sets the
** handle to NULL; acq then returns *handle = NULL and the buffer it just
** allocated is referenced by nothing (rmgr_vbuf.c, acq: hmm_alloc at the
** "we need to allocate" branch, then retain).  The property: an acquire that
** returns NULL allocated nothing that outlives it — live hmm buffers always
** equal the buffers held by non-NULL handles — and releasing every
** successful handle afterwards frees every buffer.
** Expected red? (leak per failed acquire).  Note sh_css.c holds at most 168
** records, so full exhaustion needs other users of handle_table too. */
#include "rmgr_harness.h"

#define MAXN 1100

static void test_exhaustion (hegel_testcase *tc)
{
  static struct ia_css_rmgr_vbuf_handle *got[MAXN];
  rmgr_reset ();
  HEGEL_ASSERT (ia_css_rmgr_init () == 0, "ia_css_rmgr_init failed");

  int which = hegel_draw_int (tc, 0, 1);
  struct ia_css_rmgr_vbuf_pool *pool = which ? hmm_buffer_pool : vbuf_write;
  /* Fill the table with plain refcount handles (no hmm buffer) first, so a
  ** small number of acquires reaches the limit; then acquire. */
  int prefill = hegel_draw_int (tc, 0, NUM_HANDLES);
  /* <= 32 on hmm_buffer_pool so the final releases fit in its recycle slots
  ** (overfilling it is test_hmmpool_many_inflight.c's property) */
  int nacq = hegel_draw_int (tc, 1, which ? 32 : 40);
  char msg[128];
  snprintf (msg, sizeof (msg), "%s: prefill %d slots, then %d acquires",
            which ? "hmm_buffer_pool" : "vbuf_write", prefill, nacq);
  hegel_note (tc, msg);

  static struct ia_css_rmgr_vbuf_handle fill_src;
  static struct ia_css_rmgr_vbuf_handle *fill[NUM_HANDLES];
  for (int i = 0; i < prefill; i++) {
    fill_src = (struct ia_css_rmgr_vbuf_handle){ .vptr = 0, .count = 0, .size = 1 };
    fill[i] = &fill_src;
    ia_css_rmgr_refcount_retain_vbuf (&fill[i]);
    HEGEL_ASSERT (fill[i] != NULL, "prefill retain %d failed", i);
  }

  int held = 0;
  for (int i = 0; i < nacq; i++) {
    struct ia_css_rmgr_vbuf_handle p = { .vptr = 0, .count = 0, .size = 256 };
    struct ia_css_rmgr_vbuf_handle *h = &p;
    ia_css_rmgr_acq_vbuf (pool, &h);
    got[i] = h;
    if (h) {
      HEGEL_ASSERT (h != &p, "acquire returned the caller's stack handle");
      HEGEL_ASSERT (in_table (h) && h->count == 1, "acquired handle not a counted slot");
      held++;
    } else {
      HEGEL_ASSERT (prefill + held >= NUM_HANDLES,
                    "acquire %d failed with only %d slots in use", i, prefill + held);
    }
    HEGEL_ASSERT (shim_hmm_live_count () == held,
                  "acquire %d (%s): %d live hmm buffers for %d held handles", i,
                  h ? "ok" : "failed", shim_hmm_live_count (), held);
  }

  for (int i = 0; i < nacq; i++)
    if (got[i])
      ia_css_rmgr_rel_vbuf (pool, &got[i]);
  for (int i = 0; i < prefill; i++)
    ia_css_rmgr_refcount_release_vbuf (&fill[i]);
  ia_css_rmgr_uninit ();
  HEGEL_ASSERT (shim_hmm_live_count () == 0, "%d hmm buffers left after releasing everything",
                shim_hmm_live_count ());
  HEGEL_ASSERT (table_slots_in_use () == 0, "%d slots in use at the end", table_slots_in_use ());
}

int main (void)
{
  hegel_run_test_n (test_exhaustion, 800);
  return 0;
}
