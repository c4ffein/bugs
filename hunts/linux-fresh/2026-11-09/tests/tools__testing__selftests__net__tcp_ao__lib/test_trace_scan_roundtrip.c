/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Round trip of lib/ftrace-tcp.c's trace-line parser.  For any event of
** the 13 types, formatted as the kernel's TP_printk prints it (IPv4 or
** IPv6, any ports, flags, keyid/rnext/maclen, sne):
**   - check_event_type names the right event;
**   - tracer_scan_event returns 0 and recovers every printed field;
**   - an event from a namespace that is neither ns_cookie1 nor ns_cookie2
**     is rejected;
**   - aolib_tracer_process_event discards the line iff an expectation
**     registered with __trace_event_expect matches it (fields either
**     exact or -1 wildcards), counting the match once; an expectation that
**     differs in one exact field leaves the line preserved. */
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

static bool has_flags (enum trace_events t) { return t <= TCP_AO_RNEXT_REQUEST; }
static bool has_ao (enum trace_events t)
{
  return t >= TCP_AO_HANDSHAKE_FAILURE && t <= TCP_AO_SYNACK_NO_KEY;
}

static void test_trace_scan_roundtrip (hegel_testcase *tc)
{
  ns_cookie1 = hegel_draw_u64 (tc, 1, UINT64_MAX);
  ns_cookie2 = hegel_draw_u64 (tc, 1, UINT64_MAX);
  hegel_assume (tc, ns_cookie1 != ns_cookie2);
  struct ao_event e;
  ao_draw_event (tc, &e, hegel_draw_int (tc, 0, 1) ? ns_cookie1 : ns_cookie2);
  int state = hegel_draw_int (tc, 0, (int) (sizeof ao_states / sizeof ao_states[0]) - 1);
  char line[512];
  ao_fmt_event (line, sizeof line, &e, state, true);
  hegel_note (tc, line);

  HEGEL_ASSERT (check_event_type (line) == (int) e.type, "check_event_type = %d, want %d",
                check_event_type (line), (int) e.type);

  struct trace_point tp = {};
  int ret = tracer_scan_event (line, e.type, &tp);
  HEGEL_ASSERT (ret == 0, "well-formed line rejected: %d", ret);
  HEGEL_ASSERT (tp.family == e.family, "family %d, printed %d", tp.family, e.family);
  size_t asz = e.family == AF_INET ? sizeof e.src.a4 : sizeof e.src.a6;
  HEGEL_ASSERT (!memcmp (&tp.src, &e.src, asz), "src address differs");
  HEGEL_ASSERT (!memcmp (&tp.dst, &e.dst, asz), "dst address differs");
  HEGEL_ASSERT (tp.src_port == e.sport && tp.dst_port == e.dport, "ports %u/%u, printed %u/%u",
                tp.src_port, tp.dst_port, e.sport, e.dport);
  if (has_flags (e.type)) {
    HEGEL_ASSERT (tp.L3index == e.l3index, "L3index %d, printed %d", tp.L3index, e.l3index);
    HEGEL_ASSERT (tp.fin == e.fin && tp.syn == e.syn && tp.rst == e.rst && tp.psh == e.psh
                  && tp.ack == e.ack, "flags %d%d%d%d%d, printed %d%d%d%d%d", tp.fin, tp.syn,
                  tp.rst, tp.psh, tp.ack, e.fin, e.syn, e.rst, e.psh, e.ack);
  }
  if (has_ao (e.type))
    HEGEL_ASSERT (tp.keyid == e.keyid && tp.rnext == e.rnext, "keyid/rnext %u/%u, printed %u/%u",
                  tp.keyid, tp.rnext, e.keyid, e.rnext);
  if (has_ao (e.type) && e.type != TCP_AO_SYNACK_NO_KEY)
    HEGEL_ASSERT (tp.maclen == e.maclen, "maclen %u, printed %u", tp.maclen, e.maclen);
  if (e.type >= TCP_AO_SND_SNE_UPDATE)
    HEGEL_ASSERT (tp.sne == e.sne, "sne %u, printed %u", tp.sne, e.sne);

  /* another namespace's event */
  struct ao_event other = e;
  other.net = hegel_draw_u64 (tc, 0, UINT64_MAX);
  if (other.net != ns_cookie1 && other.net != ns_cookie2) {
    char l2[512];
    ao_fmt_event (l2, sizeof l2, &other, state, true);
    struct trace_point tp2 = {};
    HEGEL_ASSERT (tracer_scan_event (l2, other.type, &tp2) != 0,
                  "event from net %" PRIu64 " accepted", other.net);
  }

  /* expectation matching through the tracer callback */
  bool wild = hegel_draw_int (tc, 0, 1);
  int mutate = hegel_draw_int (tc, -1, 4);   /* -1: exact copy */
  int sp = wild ? -1 : (int) e.sport, dp = (int) e.dport, l3 = has_flags (e.type) ? e.l3index : -1;
  int keyid = has_ao (e.type) ? (int) e.keyid : -1;
  int sne = e.type >= TCP_AO_SND_SNE_UPDATE ? (int) e.sne : -1;
  int fin = has_flags (e.type) ? e.fin : -1;
  union tcp_addr src = e.src;
  switch (mutate) {
  case 0: dp = (dp + 1) & 0xffff; break;
  case 1: if (l3 >= 0) l3++; else mutate = -2; break;
  case 2: if (keyid >= 0) keyid = (keyid + 1) & 0xff; else mutate = -2; break;
  case 3: if (fin >= 0) fin = !fin; else mutate = -2; break;
  case 4: if (e.family == AF_INET) src.a4.s_addr ^= htonl (1); else src.a6.s6_addr[15] ^= 1; break;
  }
  HEGEL_ASSERT (__trace_event_expect (e.type, e.family, src, e.dst, sp, dp, l3, fin, -1, -1, -1,
                                      -1, keyid, -1, -1, sne) == 0, "expect failed");
  enum ftracer_op op = aolib_tracer_process_event (line);
  if (mutate < 0) {
    HEGEL_ASSERT (op == FTRACER_LINE_DISCARD, "matching expectation (mutate %d) but line kept",
                  mutate);
    HEGEL_ASSERT (exp_tps_nr == 1 && exp_tps[0].matched == 1, "matched count %zu",
                  exp_tps_nr ? exp_tps[0].matched : 0);
  } else {
    HEGEL_ASSERT (op == FTRACER_LINE_PRESERVE, "expectation differing in field %d matched", mutate);
    HEGEL_ASSERT (exp_tps[0].matched == 0, "non-matching expectation counted");
  }
}

int main (void)
{
  hegel_run_test_n (test_trace_scan_roundtrip, 1000);
  return 0;
}
