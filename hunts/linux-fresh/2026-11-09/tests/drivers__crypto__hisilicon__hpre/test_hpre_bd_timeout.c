/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* hpre_is_bd_timeout (hpre_crypto.c): the DFX "request took longer than the threshold"
** check.  With a monotonic clock (reply >= request, tv_nsec in [0, 1e9)) and a
** threshold thr in microseconds:
**   - elapsed <= thr us (exactly, in ns)      -> never reported as a timeout
**   - elapsed >= thr + 2 us                   -> always reported
** (the driver works in whole microseconds; inside one microsecond of the threshold
** either answer is accepted), and the answer is monotone in the threshold. */
#include "hpre_harness.h"

static void
test_bd_timeout (hegel_testcase *tc)
{
  struct hpre_asym_request req;
  memset (&req, 0, sizeof req);
  req.req_time.tv_sec = (time64_t) HEGEL_DRAW_I64 (0, (int64_t) 1 << 40);
  req.req_time.tv_nsec = HEGEL_DRAW_INT (0, 999999999);

  /* elapsed: mostly small, sometimes up to hours */
  int64_t el_ns = HEGEL_DRAW_BOOL () ? HEGEL_DRAW_I64 (0, 5000000)
                                     : HEGEL_DRAW_I64 (0, (int64_t) 1 << 43);
  int64_t tot = req.req_time.tv_nsec + el_ns;
  stub_now.tv_sec = req.req_time.tv_sec + tot / 1000000000;
  stub_now.tv_nsec = tot % 1000000000;

  /* threshold: near the elapsed time, or anything */
  u64 thr;
  if (HEGEL_DRAW_BOOL ())
    thr = (u64) (el_ns / 1000) + (u64) HEGEL_DRAW_INT (-3, 3);
  else
    thr = HEGEL_DRAW_U64 (1, (u64) 1 << 42);
  if ((int64_t) thr < 1)
    thr = 1;

  char msg[160];
  snprintf (msg, sizeof msg, "req=%lld.%09ld now=%lld.%09ld elapsed=%lldns thr=%lluus",
            (long long) req.req_time.tv_sec, req.req_time.tv_nsec,
            (long long) stub_now.tv_sec, stub_now.tv_nsec, (long long) el_ns,
            (unsigned long long) thr);
  hegel_note (tc, msg);

  bool got = hpre_is_bd_timeout (&req, thr);
  /* compare in ns without overflow: thr <= 2^42 us -> < 2^52 ns */
  if ((u64) el_ns <= thr * 1000)
    HEGEL_ASSERT (!got, "elapsed %lld ns <= threshold %llu us but reported timeout",
                  (long long) el_ns, (unsigned long long) thr);
  if ((u64) el_ns >= (thr + 2) * 1000)
    HEGEL_ASSERT (got, "elapsed %lld ns >= threshold+2 us (%llu) but not reported",
                  (long long) el_ns, (unsigned long long) thr);
  if (got && thr > 1)
    HEGEL_ASSERT (hpre_is_bd_timeout (&req, thr - 1), "not monotone in threshold");
}

int
main (void)
{
  hegel_run_test_n (test_bd_timeout, 1500);
  return 0;
}
