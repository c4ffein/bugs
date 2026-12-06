/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* __trace_event_expect (lib/ftrace-tcp.c) grows its array with
** reallocarray and returns -ENOMEM when that fails.  Property, under one
** injected allocation failure at a drawn point of a drawn number of calls:
**   - the failing call returns -ENOMEM, every other call returns 0 or
**     -ENOMEM (a later retry may fail again, never corrupt);
**   - afterwards exp_tps[0 .. exp_tps_nr) holds exactly the expectations
**     whose calls returned 0, in order (checked through keyid);
**   - no access outside the allocated array (ASan).
** Suspect: exp_tps_size is raised before reallocarray is called and is
** not restored on failure, so the next call sees nr != size, skips the
** reallocation and stores one element past the end of the old array (or
** through NULL when the very first allocation failed). */
#include "ao_harness.h"

static int ao_alloc_calls, ao_fail_at = -1;
static void *ao_reallocarray (void *p, size_t n, size_t sz)
{
  if (ao_alloc_calls++ == ao_fail_at)
    return NULL;
  return reallocarray (p, n, sz);
}
#define reallocarray ao_reallocarray

#include "ftrace-tcp.c"

uint64_t ns_cookie1, ns_cookie2;
AO_KCONFIG_ALL_PRESENT
struct test_ftracer *create_ftracer (const char *name,
                                     enum ftracer_op (*process_line) (const char *line),
                                     void (*destructor) (struct test_ftracer *tracer),
                                     bool (*expecting_more) (void),
                                     size_t lines_buf_sz, size_t buffer_size_kb)
{ return NULL; }
int setup_trace_event (struct test_ftracer *t, const char *event, const char *filter)
{ return 0; }
const size_t tracer_get_savedlines_nr (struct test_ftracer *t) { return 0; }
const char **tracer_get_savedlines (struct test_ftracer *t) { return NULL; }

static void test_trace_expect_oom (hegel_testcase *tc)
{
  int ncalls = hegel_draw_int (tc, 1, 60);
  ao_fail_at = hegel_draw_int (tc, 0, 4);      /* which reallocation fails */
  int ok_keyids[64], nok = 0;
  char msg[96];
  snprintf (msg, sizeof msg, "%d calls, reallocation #%d fails", ncalls, ao_fail_at);
  hegel_note (tc, msg);
  union tcp_addr a = {};
  for (int i = 0; i < ncalls; i++) {
    int before = ao_alloc_calls;
    int r = __trace_event_expect (TCP_AO_MISMATCH, AF_INET, a, a, -1, -1, -1, -1, -1, -1, -1, -1,
                                  i, -1, -1, -1);
    bool injected = ao_alloc_calls > before && before == ao_fail_at;
    if (injected)
      HEGEL_ASSERT (r == -ENOMEM, "call %d: injected failure returned %d", i, r);
    HEGEL_ASSERT (r == 0 || r == -ENOMEM, "call %d returned %d", i, r);
    if (r == 0)
      ok_keyids[nok++] = i;
  }
  HEGEL_ASSERT (exp_tps_nr == (size_t) nok, "exp_tps_nr = %zu, %d calls succeeded", exp_tps_nr, nok);
  for (int i = 0; i < nok; i++)
    HEGEL_ASSERT (exp_tps[i].keyid == ok_keyids[i], "slot %d holds keyid %d, want %d", i,
                  exp_tps[i].keyid, ok_keyids[i]);
  HEGEL_ASSERT (exp_tps_nr <= exp_tps_size, "nr %zu > size %zu", exp_tps_nr, exp_tps_size);
}

int main (void)
{
  hegel_run_test_n (test_trace_expect_oom, 500);
  return 0;
}
