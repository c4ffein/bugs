/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* ia_css_rmgr_init / ia_css_rmgr_uninit (rmgr.c) and the per-pool
** ia_css_rmgr_init_vbuf / _uninit_vbuf, over repeated init/use/uninit
** cycles with kvmalloc failure injection.  Contract:
**   - init returns 0 or -ENOMEM (only when kvmalloc failed); after a failed
**     init no kvmalloc block is left
**   - after a successful init the recycling pool has a zeroed handle array
**     of .size entries and the non-recycling pools have none (size 0)
**   - uninit hmm_frees every recycled buffer, frees the array, and is safe
**     to call twice; init after uninit works again (the hmm pool keeps its
**     32-slot size across cycles)
**   - between init and uninit, acquire/release of up to 32 buffers works
** Expected green. */
#include "rmgr_harness.h"

static void test_init_uninit (hegel_testcase *tc)
{
  char msg[96];
  rmgr_reset ();
  int cycles = hegel_draw_int (tc, 1, 4);
  for (int c = 0; c < cycles; c++) {
    shim_kv_calls = 0;
    shim_kv_fail_at = hegel_draw_int (tc, -1, 1);
    snprintf (msg, sizeof (msg), "cycle %d: kvmalloc call %d fails", c, shim_kv_fail_at);
    hegel_note (tc, msg);
    int err = ia_css_rmgr_init ();
    bool failed = shim_kv_fail_at >= 0 && shim_kv_fail_at < shim_kv_calls;
    shim_kv_fail_at = -1;
    if (failed) {
      HEGEL_ASSERT (err == -ENOMEM, "init with a kvmalloc failure returned %d", err);
      HEGEL_ASSERT (shim_kv_live == 0, "failed init left %ld kvmalloc blocks", shim_kv_live);
      HEGEL_ASSERT (hmm_buffer_pool->handles == NULL, "failed init left a handle array");
      continue;
    }
    HEGEL_ASSERT (err == 0, "init returned %d", err);
    HEGEL_ASSERT (hmm_buffer_pool->size == 32, "hmm pool size %u after init",
                  hmm_buffer_pool->size);
    HEGEL_ASSERT (hmm_buffer_pool->handles != NULL, "hmm pool has no handle array");
    HEGEL_ASSERT (pool_entries (hmm_buffer_pool) == 0, "fresh hmm pool not empty");
    HEGEL_ASSERT (vbuf_ref->size == 0 && vbuf_ref->handles == NULL, "vbuf_ref has an array");
    HEGEL_ASSERT (vbuf_write->size == 0 && vbuf_write->handles == NULL,
                  "vbuf_write has an array");
    HEGEL_ASSERT (shim_kv_live == 1, "%ld kvmalloc blocks after init", shim_kv_live);

    /* use the pool: acquire n, release them all (they get recycled) */
    struct ia_css_rmgr_vbuf_handle *h[32];
    int n = hegel_draw_int (tc, 0, 32);
    int before = shim_hmm_live_count ();
    for (int i = 0; i < n; i++) {
      struct ia_css_rmgr_vbuf_handle p = { .vptr = 0, .count = 0, .size = 64 };
      h[i] = &p;
      ia_css_rmgr_acq_vbuf (hmm_buffer_pool, &h[i]);
      HEGEL_ASSERT (h[i] && h[i] != &p && h[i]->vptr, "acquire %d failed", i);
    }
    for (int i = 0; i < n; i++)
      ia_css_rmgr_rel_vbuf (hmm_buffer_pool, &h[i]);
    HEGEL_ASSERT (pool_entries (hmm_buffer_pool) == n, "%d pooled after %d releases",
                  pool_entries (hmm_buffer_pool), n);
    HEGEL_ASSERT (shim_hmm_live_count () == before + n, "buffers: %d live, want %d",
                  shim_hmm_live_count (), before + n);

    ia_css_rmgr_uninit ();
    HEGEL_ASSERT (shim_hmm_live_count () == 0, "%d hmm buffers after uninit",
                  shim_hmm_live_count ());
    HEGEL_ASSERT (shim_kv_live == 0, "%ld kvmalloc blocks after uninit", shim_kv_live);
    HEGEL_ASSERT (hmm_buffer_pool->handles == NULL, "uninit left the handle array");
    HEGEL_ASSERT (table_slots_in_use () == 0, "%d slots in use after uninit",
                  table_slots_in_use ());
    if (HEGEL_DRAW_BOOL ()) {
      ia_css_rmgr_uninit (); /* second uninit: must be a no-op */
      HEGEL_ASSERT (shim_kv_live == 0, "double uninit changed kvmalloc count");
    }
  }
}

int main (void)
{
  hegel_run_test_n (test_init_uninit, 800);
  return 0;
}
