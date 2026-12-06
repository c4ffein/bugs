/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* free_expected_events (lib/ftrace-tcp.c, run from the tracer destructor)
** must release the expectations array __trace_event_expect allocated and
** leave the list empty.  Property, after 1..40 expectations:
**   - the array pointer held in exp_tps is passed to free();
**   - exp_tps_nr is 0 afterwards, so a later __trace_event_expect (or
**     aolib_tracer_expecting_more / print_match_stats) does not walk a
**     list whose storage is gone.
** Suspect: the function sets exp_tps = NULL *before* free(exp_tps), so it
** frees NULL and leaks the array, and it never resets exp_tps_nr.
** free() is interposed (macro before the #include) to record pointers. */
#include "ao_harness.h"

static void *ao_freed[256];
static int ao_nfreed;
static void ao_free (void *p)
{
  if (p && ao_nfreed < 256)
    ao_freed[ao_nfreed++] = p;
  free (p);
}
#define free ao_free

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

static void test_trace_expect_free (hegel_testcase *tc)
{
  int n = hegel_draw_int (tc, 1, 40);
  union tcp_addr a = {};
  for (int i = 0; i < n; i++)
    HEGEL_ASSERT (__trace_event_expect ((enum trace_events) hegel_draw_int (tc, 0, __MAX_TRACE_EVENTS - 1),
                                        AF_INET, a, a, -1, -1, -1, -1, -1, -1, -1, -1, i, -1, -1,
                                        -1) == 0, "expect %d failed", i);
  void *arr = exp_tps;
  HEGEL_ASSERT (arr != NULL, "no array after %d expectations", n);
  ao_nfreed = 0;
  free_expected_events ();
  bool freed = false;
  for (int i = 0; i < ao_nfreed; i++)
    if (ao_freed[i] == arr)
      freed = true;
  HEGEL_ASSERT (freed, "free_expected_events did not free the %d-entry expectations array", n);
  HEGEL_ASSERT (exp_tps_nr == 0, "exp_tps_nr = %zu after free_expected_events (array gone)",
                exp_tps_nr);
}

int main (void)
{
  hegel_run_test_n (test_trace_expect_free, 200);
  return 0;
}
