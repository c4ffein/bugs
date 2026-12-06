/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* setup_aolib_ftracer (lib/ftrace-tcp.c) against create_ftracer's
** prototype in aolib.h:
**     create_ftracer(name, process_line, destructor, expecting_more,
**                    size_t lines_buf_sz, size_t buffer_size_kb)
** Property: the tracer gets DEFAULT_TRACER_LINES_ARR saved-line slots and
** a DEFAULT_FTRACE_BUFFER_KB trace buffer (the names of the two macros say
** which is which), the aolib callbacks, and then every one of the 13 tcp
** events is enabled as "tcp/<event>" with a filter naming both namespace
** cookies.
** Suspect: the call passes DEFAULT_FTRACE_BUFFER_KB (10000) as
** lines_buf_sz and DEFAULT_TRACER_LINES_ARR (200) as buffer_size_kb, i.e.
** a 10000-line array and a 200 KB buffer instead of 200 lines and 10 MB.
** create_ftracer and setup_trace_event are recording stubs here. */
#include "ao_harness.h"
#include "ftrace-tcp.c"

uint64_t ns_cookie1, ns_cookie2;
AO_KCONFIG_ALL_PRESENT

static int ao_created;
static size_t ao_lines_sz, ao_buf_kb;
static enum ftracer_op (*ao_process) (const char *);
static char ao_events[__MAX_TRACE_EVENTS + 4][64];
static char ao_filters[__MAX_TRACE_EVENTS + 4][128];
static int ao_nevents;
static char ao_dummy_tracer;

struct test_ftracer *create_ftracer (const char *name,
                                     enum ftracer_op (*process_line) (const char *line),
                                     void (*destructor) (struct test_ftracer *tracer),
                                     bool (*expecting_more) (void),
                                     size_t lines_buf_sz, size_t buffer_size_kb)
{
  ao_created++;
  ao_lines_sz = lines_buf_sz;
  ao_buf_kb = buffer_size_kb;
  ao_process = process_line;
  return (struct test_ftracer *) &ao_dummy_tracer;
}

int setup_trace_event (struct test_ftracer *t, const char *event, const char *filter)
{
  if (ao_nevents < __MAX_TRACE_EVENTS + 4) {
    snprintf (ao_events[ao_nevents], sizeof ao_events[0], "%s", event);
    snprintf (ao_filters[ao_nevents], sizeof ao_filters[0], "%s", filter);
  }
  ao_nevents++;
  return 0;
}
const size_t tracer_get_savedlines_nr (struct test_ftracer *t) { return 0; }
const char **tracer_get_savedlines (struct test_ftracer *t) { return NULL; }

static void test_ftracer_setup (hegel_testcase *tc)
{
  ns_cookie1 = hegel_draw_u64 (tc, 0, UINT64_MAX);
  ns_cookie2 = hegel_draw_u64 (tc, 0, UINT64_MAX);
  int ret = setup_aolib_ftracer ();
  HEGEL_ASSERT (ret == 0, "setup_aolib_ftracer = %d", ret);
  HEGEL_ASSERT (ao_created == 1, "create_ftracer called %d times", ao_created);
  HEGEL_ASSERT (ao_process == aolib_tracer_process_event, "wrong line callback");
  HEGEL_ASSERT (ao_lines_sz == DEFAULT_TRACER_LINES_ARR,
                "saved-lines array of %zu entries, DEFAULT_TRACER_LINES_ARR is %d", ao_lines_sz,
                DEFAULT_TRACER_LINES_ARR);
  HEGEL_ASSERT (ao_buf_kb == DEFAULT_FTRACE_BUFFER_KB,
                "trace buffer of %zu KB, DEFAULT_FTRACE_BUFFER_KB is %d", ao_buf_kb,
                DEFAULT_FTRACE_BUFFER_KB);
  HEGEL_ASSERT (ao_nevents == __MAX_TRACE_EVENTS, "%d events enabled, want %d", ao_nevents,
                __MAX_TRACE_EVENTS);
  char c1[32], c2[32];
  snprintf (c1, sizeof c1, "%" PRIu64, ns_cookie1);
  snprintf (c2, sizeof c2, "%" PRIu64, ns_cookie2);
  for (int i = 0; i < __MAX_TRACE_EVENTS; i++) {
    char want[64];
    snprintf (want, sizeof want, "tcp/%s", trace_event_names[i]);
    HEGEL_ASSERT (!strcmp (ao_events[i], want), "event %d enabled as %s, want %s", i,
                  ao_events[i], want);
    HEGEL_ASSERT (strstr (ao_filters[i], c1) && strstr (ao_filters[i], c2),
                  "filter \"%s\" misses a cookie (%s, %s)", ao_filters[i], c1, c2);
  }
}

int main (void)
{
  hegel_run_test_n (test_ftracer_setup, 100);
  return 0;
}
