/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Target:    fs/exfat/misc.c  exfat_update_bhs(), exfat_update_bh()
** Property:  after exfat_update_bhs (bhs, n, sync) every one of the n
**            buffers was marked up to date and dirty exactly once, and
**            none beyond n was touched.  With sync: each was submitted
**            exactly once with REQ_SYNC and never waited on before that,
**            each was waited on exactly once (also the ones after a failed
**            one), and the result is -EIO if any write failed, 0
**            otherwise.  Without sync: nothing is submitted or
**            waited on, the buffers stay dirty, the result is 0.
**            exfat_update_bh (bh, sync) marks the buffer the same way and
**            returns sync_dirty_buffer()'s result with sync, 0 without
** Contract:  the caller releases every buffer right after the call and
**            trusts the result to say whether the entry set reached the
**            medium: fs/exfat/dir.c:581-588 (bforget on error, brelse
**            otherwise); a buffer still under I/O, or an error that a
**            later successful buffer hides, would break that.  Single
**            buffer: fs/exfat/fatent.c:28, 39, fs/exfat/balloc.c:193, 215
** Inputs:    n 0..8 buffers (an entry set spans at most DIR_CACHE_SIZE = 3,
**            more when the cache is dynamic), two extra ones after the
**            array that must stay untouched; per buffer, whether its write
**            fails; sync on or off; for exfat_update_bh, the value
**            sync_dirty_buffer returns (0 or -EIO)
** Would catch: the wait loop stopping at the first error; the error of an
**            early buffer overwritten by a later success; an off-by-one in
**            either loop; I/O started on the non-sync path
** Artifact risk: the buffer heads are the shim's (shim/kshim.h): they
**            record calls and do no I/O, so this checks the control flow of
**            the two functions, not the block layer.  A write "fails" by
**            setting the buffer's write_io_error bit at submission */

#include "common.h"

#define MAX_BHS 8

static void prop_update_bhs (hegel_testcase * tc)
{
  struct buffer_head   store[MAX_BHS + 2];
  struct buffer_head * bhs[MAX_BHS + 2];
  char buf[128];

  int  n    = hegel_draw_int (tc, 0, MAX_BHS);
  bool sync = hegel_draw_bool (tc);
  bool any_failed = false;

  memset (store, 0, sizeof (store));
  for (int i = 0; i < MAX_BHS + 2; i++)
    bhs[i] = &store[i];
  for (int i = 0; i < n; i++) {
    store[i].fail_write = hegel_draw_bool (tc);
    if (store[i].fail_write)
      any_failed = true;
  }

  /* exfat_update_bh, on a buffer of its own. */
  struct buffer_head single;
  memset (&single, 0, sizeof (single));
  bool single_sync = hegel_draw_bool (tc);
  single.sync_result = hegel_draw_bool (tc) ? -EIO : 0;

  snprintf (buf, sizeof (buf), "n=%d sync=%d any_failed=%d; single: sync=%d result=%d",
            n, (int) sync, (int) any_failed, (int) single_sync, single.sync_result);
  hegel_note (tc, buf);

  int err = exfat_update_bhs (bhs, n, sync);

  for (int i = 0; i < n; i++) {
    HEGEL_ASSERT (store[i].uptodate && store[i].n_set_uptodate == 1,
                  "buffer %d of %d: set uptodate %d times", i, n, store[i].n_set_uptodate);
    HEGEL_ASSERT_EQ (store[i].n_mark_dirty, 1, "buffer %d of %d", i, n);
    HEGEL_ASSERT_EQ (store[i].n_synced, 0, "buffer %d of %d", i, n);
    if (sync) {
      HEGEL_ASSERT_EQ (store[i].n_submitted, 1, "buffer %d of %d", i, n);
      HEGEL_ASSERT_EQ (store[i].last_op_flags, REQ_SYNC, "buffer %d of %d", i, n);
      HEGEL_ASSERT_EQ (store[i].n_waited, 1, "buffer %d of %d not waited on", i, n);
      HEGEL_ASSERT_EQ (store[i].waited_before_submit, 0, "buffer %d of %d", i, n);
    } else {
      HEGEL_ASSERT_EQ (store[i].n_submitted, 0, "buffer %d of %d, sync off", i, n);
      HEGEL_ASSERT_EQ (store[i].n_waited, 0, "buffer %d of %d, sync off", i, n);
      HEGEL_ASSERT (store[i].dirty, "buffer %d of %d is not dirty, sync off", i, n);
    }
  }
  for (int i = n; i < MAX_BHS + 2; i++)
    HEGEL_ASSERT (store[i].n_set_uptodate == 0 && store[i].n_mark_dirty == 0
                  && store[i].n_submitted == 0 && store[i].n_waited == 0,
                  "buffer %d touched, beyond nr_bhs=%d", i, n);

  HEGEL_ASSERT_EQ (err, (sync && any_failed) ? -EIO : 0,
                   "exfat_update_bhs result, n=%d sync=%d any_failed=%d",
                   n, (int) sync, (int) any_failed);

  int single_err = exfat_update_bh (&single, single_sync);
  HEGEL_ASSERT (single.uptodate && single.n_set_uptodate == 1 && single.n_mark_dirty == 1,
                "exfat_update_bh did not mark the buffer once");
  HEGEL_ASSERT_EQ (single.n_synced, single_sync ? 1 : 0, "sync_dirty_buffer calls");
  HEGEL_ASSERT_EQ (single_err, single_sync ? single.sync_result : 0,
                   "exfat_update_bh result");
}

int main (void)
{
  hegel_run_test_n (prop_update_bhs, 2000);
  return 0;
}
