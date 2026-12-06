/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* counter_watch_events option parsing against a model.
** For 0..6 "-w" options, each a comma-separated list of valid sub-options
** in any order (scope_*, comp_*, evt_*, chan=, id=, parent= with values that
** fit the u8 fields, written with optional leading zeros or '+'), plus
** "-n <dev>", "-l 1", optional "-d", and stray non-option words anywhere:
**   - the tool exits 0 after one event;
**   - it opens /dev/counter<dev>;
**   - it adds exactly one watch per -w, in order (or the documented default
**     comp_count,scope_count,evt_ovf_udf when there is none), each equal to
**     the model: defaults scope_device / comp_none / evt_ovf / 0, the last
**     occurrence of a sub-option wins;
**   - every watch is added before events are enabled, enable happens once. */
#include "counter_harness.h"

struct mw { uint8_t type, scope, parent, id, event, channel; };

static void fmt_num (hegel_testcase *tc, char *out, size_t cap, unsigned v)
{
  int style = hegel_draw_int (tc, 0, 2);
  if (style == 0)
    snprintf (out, cap, "%u", v);
  else if (style == 1)
    snprintf (out, cap, "%0*u", hegel_draw_int (tc, 1, 6), v);
  else
    snprintf (out, cap, "+%u", v);
}

static void test_model (hegel_testcase *tc)
{
  struct argv_b a;
  struct mw model[8];
  av_init (&a);
  av_push (tc, &a, "counter_watch_events");
  int dev = hegel_draw_int (tc, 0, 1000);
  char num[32];
  snprintf (num, sizeof num, "%d", dev);
  bool longform = hegel_draw_bool (tc);
  av_push (tc, &a, longform ? "--device-num" : "-n");
  av_push (tc, &a, num);
  av_push (tc, &a, "-l");
  av_push (tc, &a, "1");
  if (hegel_draw_bool (tc))
    av_push (tc, &a, "-d");

  int nw = hegel_draw_int (tc, 0, 6);
  for (int w = 0; w < nw; w++) {
    struct mw m = { 0, 0, 0, 0, 0, 0 };
    char spec[512];
    size_t o = 0;
    spec[0] = 0;
    int k = hegel_draw_int (tc, 0, 6);
    for (int j = 0; j < k; j++) {
      char item[64];
      int kind = hegel_draw_int (tc, 0, 5);
      unsigned v;
      char vs[32];
      switch (kind) {
      case 0: v = (unsigned) hegel_draw_int (tc, 0, 2); m.scope = (uint8_t) v;
        snprintf (item, sizeof item, "%s", scope_opt[v]); break;
      case 1: v = (unsigned) hegel_draw_int (tc, 0, 5); m.type = (uint8_t) v;
        snprintf (item, sizeof item, "%s", comp_opt[v]); break;
      case 2: v = (unsigned) hegel_draw_int (tc, 0, 7); m.event = (uint8_t) v;
        snprintf (item, sizeof item, "%s", evt_opt[v]); break;
      case 3: v = (unsigned) hegel_draw_int (tc, 0, 255); m.channel = (uint8_t) v;
        fmt_num (tc, vs, sizeof vs, v); snprintf (item, sizeof item, "chan=%s", vs); break;
      case 4: v = (unsigned) hegel_draw_int (tc, 0, 255); m.id = (uint8_t) v;
        fmt_num (tc, vs, sizeof vs, v); snprintf (item, sizeof item, "id=%s", vs); break;
      default: v = (unsigned) hegel_draw_int (tc, 0, 255); m.parent = (uint8_t) v;
        fmt_num (tc, vs, sizeof vs, v); snprintf (item, sizeof item, "parent=%s", vs); break;
      }
      o += (size_t) snprintf (spec + o, sizeof spec - o, "%s%s", j ? "," : "", item);
    }
    model[w] = m;
    if (hegel_draw_bool (tc))
      av_push (tc, &a, "stray-word");
    if (hegel_draw_bool (tc)) {
      av_push (tc, &a, "-w");
      av_push (tc, &a, spec);
    } else {
      char joined[600];
      snprintf (joined, sizeof joined, "--watch=%s", spec);
      av_push (tc, &a, joined);
    }
  }
  av_note (tc, &a);

  int rc = run_tool (&a, 1);
  HEGEL_ASSERT (rc == 0, "tool exited %d on valid options", rc);
  char want_path[64];
  snprintf (want_path, sizeof want_path, "/dev/counter%d", dev);
  HEGEL_ASSERT (fake_open_calls == 1 && strcmp (fake_path, want_path) == 0,
                "opened '%s' (%d calls), want '%s'", fake_path, fake_open_calls, want_path);
  int expect_n = nw ? nw : 1;
  HEGEL_ASSERT (fake_nw == expect_n, "%d watches added, want %d", fake_nw, expect_n);
  for (int w = 0; w < expect_n; w++) {
    struct mw m = nw ? model[w]
                     : (struct mw) { COUNTER_COMPONENT_COUNT, COUNTER_SCOPE_COUNT, 0, 0,
                                     COUNTER_EVENT_OVERFLOW_UNDERFLOW, 0 };
    const struct counter_watch *g = &fake_w[w];
    HEGEL_ASSERT (g->component.type == m.type && g->component.scope == m.scope &&
                  g->component.parent == m.parent && g->component.id == m.id &&
                  g->event == m.event && g->channel == m.channel,
                  "watch %d: got type=%u scope=%u parent=%u id=%u event=%u chan=%u, "
                  "want %u %u %u %u %u %u", w, g->component.type, g->component.scope,
                  g->component.parent, g->component.id, g->event, g->channel,
                  m.type, m.scope, m.parent, m.id, m.event, m.channel);
  }
  HEGEL_ASSERT (fake_enable_calls == 1 && fake_add_after_enable == 0,
                "enable called %d times, %d watch(es) added after enable",
                fake_enable_calls, fake_add_after_enable);
  HEGEL_ASSERT (fake_bad_req == 0 && fake_bad_fd == 0, "unexpected ioctl or fd");
}

int main (void)
{
  hegel_run_test_n (test_model, 1000);
  return 0;
}
