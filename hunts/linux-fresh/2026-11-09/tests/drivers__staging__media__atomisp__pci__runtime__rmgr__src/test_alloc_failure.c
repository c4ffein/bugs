/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* hmm_buffer_pool when hmm_alloc() fails (returns 0, as __hmm_alloc does on
** any error).
**
** ia_css_rmgr_acq_vbuf() does not check the allocation: it retains the
** handle anyway and returns a counted slot whose vptr is 0.  A caller that
** sees vptr == 0 and gives the handle back with ia_css_rmgr_rel_vbuf()
** recycles a vptr-0 entry into the pool (count 1).  A later acquire of that
** size pops it, sees vptr == 0, treats it as "not popped", hmm_allocs into
** the pool's own slot and retains it a second time: the caller gets a
** handle with count 2, which its single release never frees or recycles.
** The property, for a caller that releases every handle it got (failed or
** not): every successful acquire returns a count-1 handle with a live
** buffer, no slot or buffer is leaked, and after releasing all and
** ia_css_rmgr_uninit() nothing is left.  (sh_css.c itself returns -EINVAL on
** vptr 0 without releasing, which leaks the slot instead.)
** Expected red?. */
#include "rmgr_harness.h"

#define MAXLIVE 16

static void test_alloc_failure (hegel_testcase *tc)
{
  struct ia_css_rmgr_vbuf_handle *live[MAXLIVE];
  int nlive = 0;
  char msg[128];

  rmgr_reset ();
  HEGEL_ASSERT (ia_css_rmgr_init () == 0, "ia_css_rmgr_init failed");

  int nops = hegel_draw_int (tc, 1, 60);
  for (int op = 0; op < nops; op++) {
    bool acquire = nlive == 0 || (nlive < MAXLIVE && HEGEL_DRAW_BOOL ());
    if (acquire) {
      u32 size = 64 * (u32)hegel_draw_int (tc, 1, 2);
      shim_hmm_fail = hegel_draw_int (tc, 0, 3) == 0;
      snprintf (msg, sizeof (msg), "acquire size %u%s (live %d, pooled %d)", size,
                shim_hmm_fail ? " with hmm_alloc failing" : "", nlive,
                pool_entries (hmm_buffer_pool));
      hegel_note (tc, msg);
      struct ia_css_rmgr_vbuf_handle p = { .vptr = 0, .count = 0, .size = size };
      struct ia_css_rmgr_vbuf_handle *h = &p;
      ia_css_rmgr_acq_vbuf (hmm_buffer_pool, &h);
      shim_hmm_fail = false;
      if (h == NULL || h == &p) {
        /* nothing was handed out; nothing to give back */
      } else if (h->vptr == 0) {
        /* allocation failed: a careful caller gives the handle back */
        ia_css_rmgr_rel_vbuf (hmm_buffer_pool, &h);
      } else {
        HEGEL_ASSERT (in_table (h), "acquired handle not in handle_table");
        HEGEL_ASSERT (h->count == 1, "acquired handle has count %u, want 1", h->count);
        HEGEL_ASSERT (h->size == size, "acquired size %u, want %u", h->size, size);
        HEGEL_ASSERT (shim_hmm_is_live (h->vptr), "acquired vptr 0x%x not live", h->vptr);
        live[nlive++] = h;
      }
    } else {
      int i = hegel_draw_int (tc, 0, nlive - 1);
      struct ia_css_rmgr_vbuf_handle *h = live[i];
      hegel_note (tc, "release");
      ia_css_rmgr_rel_vbuf (hmm_buffer_pool, &h);
      live[i] = live[--nlive];
    }
    /* buffers: each live hmm buffer belongs to a live handle or a pool entry */
    int pooled_with_buf = 0;
    if (hmm_buffer_pool->handles)
      for (u32 k = 0; k < hmm_buffer_pool->size; k++)
        if (hmm_buffer_pool->handles[k] && hmm_buffer_pool->handles[k]->vptr)
          pooled_with_buf++;
    HEGEL_ASSERT (shim_hmm_live_count () == nlive + pooled_with_buf,
                  "%d live hmm buffers, %d live handles + %d pooled buffers",
                  shim_hmm_live_count (), nlive, pooled_with_buf);
    HEGEL_ASSERT (table_slots_in_use () == nlive + pool_entries (hmm_buffer_pool),
                  "%d slots in use, %d live + %d pooled", table_slots_in_use (), nlive,
                  pool_entries (hmm_buffer_pool));
  }

  while (nlive > 0) {
    struct ia_css_rmgr_vbuf_handle *h = live[--nlive];
    ia_css_rmgr_rel_vbuf (hmm_buffer_pool, &h);
  }
  ia_css_rmgr_uninit ();
  HEGEL_ASSERT (shim_hmm_live_count () == 0, "%d hmm buffers left after uninit",
                shim_hmm_live_count ());
  HEGEL_ASSERT (table_slots_in_use () == 0, "%d slots in use after uninit",
                table_slots_in_use ());
}

int main (void)
{
  hegel_run_test_n (test_alloc_failure, 1000);
  return 0;
}
