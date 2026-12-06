/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* include/linux/refcount.h: the _acquire forms of add/inc_not_zero against
** the plain ones.  The kernel-doc of refcount_inc_not_zero_acquire says
** "Similar to refcount_inc_not_zero(), but provides acquire memory ordering
** on success", and refcount_add_not_zero_acquire repeats refcount_add_not_
** zero's "Will saturate at REFCOUNT_SATURATED and WARN. Return: false if the
** passed refcount is 0, true otherwise".  Single-threaded, ordering is
** invisible, so for every starting value (0, small, near INT_MAX,
** saturated) and amount the two forms must return the same thing, leave
** the same value and WARN the same number of times.
** The acquire forms go through __refcount_add_not_zero_limited_acquire with
** limit INT_MAX, whose early "i > limit - old" check refuses an overflow
** without saturating, and for a negative (saturated) old computes
** INT_MAX - old, which wraps.  A divergence there is reported as is: the
** doc and the code disagree, whichever is meant. */
#include "hegel_c.h"

#define __rust_helper
#include "rust/helpers/refcount.c"
#include "lib/refcount.c"

static int
draw_value (hegel_testcase * tc)
{
  switch (hegel_draw_int (tc, 0, 3)) {
  case 0: return hegel_draw_int (tc, 0, 100);
  case 1: return INT_MAX - hegel_draw_int (tc, 0, 3);
  case 2: return REFCOUNT_SATURATED;
  default: return hegel_draw_int (tc, 0, INT_MAX);
  }
}

static void
test_acquire_matches_plain (hegel_testcase * tc)
{
  int v = draw_value (tc);
  bool inc = hegel_draw_bool (tc);
  int i = inc ? 1 : (hegel_draw_bool (tc) ? hegel_draw_int (tc, 1, 4)
                                          : hegel_draw_int (tc, 1, INT_MAX));
  refcount_t plain = REFCOUNT_INIT (v), acq = REFCOUNT_INIT (v);
  kshim_warn_fatal = 0;

  kshim_warn_count = 0;
  bool rp = inc ? refcount_inc_not_zero (&plain) : refcount_add_not_zero (i, &plain);
  int wp = kshim_warn_count;

  kshim_warn_count = 0;
  bool ra = inc ? refcount_inc_not_zero_acquire (&acq) : refcount_add_not_zero_acquire (i, &acq);
  int wa = kshim_warn_count;

  char note[120];
  snprintf (note, sizeof note, "start %d, %s %d: plain -> %d (ret %d, %d warns)", v,
            inc ? "inc" : "add", i, (int) refcount_read (&plain), rp, wp);
  hegel_note (tc, note);
  HEGEL_ASSERT (ra == rp, "acquire form returned %d, plain %d (start %d, amount %d)", ra, rp, v, i);
  HEGEL_ASSERT (refcount_read (&acq) == refcount_read (&plain),
                "acquire form left %d, plain %d (start %d, amount %d)",
                (int) refcount_read (&acq), (int) refcount_read (&plain), v, i);
  HEGEL_ASSERT (wa == wp, "acquire form WARNed %d times, plain %d (start %d, amount %d)",
                wa, wp, v, i);
}

/* The limited form itself, on its documented use (mm/mmap_lock.c): with a
** limit L, an increment that would pass L fails and leaves the counter;
** otherwise it behaves as refcount_add_not_zero.  Checked for values and
** limits in the ordinary range only. */
static void
test_limited (hegel_testcase * tc)
{
  int limit = hegel_draw_int (tc, 1, INT_MAX);
  int v = hegel_draw_int (tc, 0, limit);
  int i = hegel_draw_int (tc, 1, 4);
  refcount_t r = REFCOUNT_INIT (v);
  int old = -7;
  kshim_warn_fatal = 1;          /* nothing here may WARN */
  bool got = __refcount_add_not_zero_limited_acquire (i, &r, &old, limit);
  bool want = v != 0 && (long long) v + i <= limit;
  HEGEL_ASSERT (got == want, "limited(i=%d, v=%d, limit=%d) returned %d, want %d",
                i, v, limit, got, want);
  HEGEL_ASSERT (old == v, "limited reported old %d, was %d", old, v);
  int after = (int) refcount_read (&r);
  HEGEL_ASSERT (after == (want ? v + i : v), "limited left %d (start %d, i %d, limit %d)",
                after, v, i, limit);
}

int
main (void)
{
  hegel_run_test_n (test_acquire_matches_plain, 1000);
  hegel_run_test_n (test_limited, 1000);
  return 0;
}
