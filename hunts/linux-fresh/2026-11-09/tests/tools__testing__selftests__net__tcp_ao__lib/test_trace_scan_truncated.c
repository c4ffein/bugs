/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* A trace line that stops before all the fields of its event's format must
** not be accepted.  tracer_scan_event (lib/ftrace-tcp.c) logs "Couldn't
** parse trace event, matched = N/M" when sscanf matches fewer fields but
** carries on: the unmatched outputs (family, src, dest, the five flag
** chars, netns_cookie) are then used as they are -- NULL pointers are
** skipped, the char and u64 locals are uninitialized.  Property: for every
** strict prefix of a well-formed line (cut at a field boundary or
** anywhere, as long as at least the start of the last conversion is cut
** off), tracer_scan_event returns non-zero.
**
** The cookie case is deterministic: "<event>: net=<cookie>" alone, with
** <cookie> one of the test's namespaces, has nothing else to fail on.
** Flag cases depend on uninitialized stack; the stack is painted with ' '
** (a valid "flag not set" char) first so the run does not hinge on luck;
** run fork-clean if the shrink is unstable. */
#include "ao_harness.h"
#include "ftrace-tcp.c"
#include "ao_trace_gen.h"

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

__attribute__ ((noinline)) static int scan_painted (const char *line, enum trace_events t,
                                                    struct trace_point *tp)
{
  ao_paint_stack (' ');
  return tracer_scan_event (line, t, tp);
}

static void test_trace_scan_truncated (hegel_testcase *tc)
{
  ns_cookie1 = hegel_draw_u64 (tc, 1, UINT64_MAX);
  ns_cookie2 = ns_cookie1 ^ 1;
  struct ao_event e;
  ao_draw_event (tc, &e, ns_cookie1);
  char line[512];
  int n = ao_fmt_event (line, sizeof line, &e, 0, false);
  HEGEL_ASSERT (n > 0 && n < (int) sizeof line, "format failed");

  /* The cut must remove at least the first character of the format's last
  ** conversion (the 5th flag char, maclen's, rnext's or sne's value):
  ** a cut inside the last value leaves a shorter but complete line. */
  int limit;
  if (e.type <= TCP_HASH_AO_REQUIRED)
    limit = (int) (strchr (line, '[') - line) + 5;
  else if (e.type <= TCP_AO_RNEXT_REQUEST)
    limit = (int) (strstr (line, " maclen=") - line) + 8;
  else if (e.type == TCP_AO_SYNACK_NO_KEY)
    limit = (int) (strstr (line, " rnext=") - line) + 7;
  else
    limit = (int) (strstr (line, " sne=") - line) + 5;

  /* cut: at a space (a field boundary) or anywhere after the event name */
  int name_len = (int) strlen (trace_event_names[e.type]);
  int cut;
  if (hegel_draw_int (tc, 0, 1)) {
    int spaces[64], ns = 0;
    for (int i = name_len; i <= limit && ns < 64; i++)
      if (line[i] == ' ')
        spaces[ns++] = i;
    HEGEL_ASSERT (ns > 0, "no field boundary in %s", line);
    cut = spaces[hegel_draw_int (tc, 0, ns - 1)];
  } else {
    cut = hegel_draw_int (tc, name_len, limit);
  }
  line[cut] = '\0';
  hegel_note (tc, line);

  struct trace_point tp = {};
  int ret = scan_painted (line, e.type, &tp);
  if (ret == 0) {
    char msg[96];
    snprintf (msg, sizeof msg, "accepted: family %d sport %u dport %u", tp.family, tp.src_port,
              tp.dst_port);
    hegel_note (tc, msg);
  }
  HEGEL_ASSERT (ret != 0, "truncated line (%d of %d chars) accepted by tracer_scan_event", cut, n);
}

int main (void)
{
  hegel_run_test_n (test_trace_scan_truncated, 1000);
  return 0;
}
