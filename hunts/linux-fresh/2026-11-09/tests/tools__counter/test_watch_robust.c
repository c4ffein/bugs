/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* counter_watch_events on arbitrary command lines: option letters (known
** and unknown, with and without arguments, grouped), and -w strings built
** from sub-option names, fragments of them, '=', ',', digits and junk.
** Whatever the input: no memory error (ASan), no hang, exit status 0 or 1,
** and every watch handed to the device has type < 6, scope < 3 and event < 8
** (the indices -d's print_watch and the event loop use into the name tables).
** When the device cannot be opened the tool must still exit cleanly. */
#include "counter_harness.h"

static const char *const frags[] = {
  "scope_device", "scope_signal", "scope_count", "comp_none", "comp_signal", "comp_count",
  "comp_function", "comp_synapse_action", "comp_extension", "evt_ovf", "evt_udf",
  "evt_ovf_udf", "evt_threshold", "evt_index", "evt_change_of_state", "evt_capture",
  "evt_direction_change", "chan", "id", "parent", "=", ",", "0", "7", "255", "999", "-1",
  "scope", "comp_", "evt", "x", " ", "%s", "%n", "==", ",,",
};
#define NFRAGS ((int) (sizeof frags / sizeof frags[0]))

static const char *const flags[] = {
  "-d", "-h", "-n", "-l", "-w", "-x", "-dw", "-n3", "-l0", "--debug", "--loop", "--watch",
  "--device-num", "--wat", "--", "-", "plain",
};
#define NFLAGS ((int) (sizeof flags / sizeof flags[0]))

static void test_robust (hegel_testcase *tc)
{
  struct argv_b a;
  av_init (&a);
  av_push (tc, &a, "counter_watch_events");
  int nargs = hegel_draw_int (tc, 0, 10);
  for (int i = 0; i < nargs; i++) {
    if (hegel_draw_bool (tc)) {
      av_push (tc, &a, flags[hegel_draw_int (tc, 0, NFLAGS - 1)]);
    } else {
      char s[256];
      size_t o = 0;
      s[0] = 0;
      int nf = hegel_draw_int (tc, 0, 8);
      for (int j = 0; j < nf && o < 200; j++)
        o += (size_t) snprintf (s + o, sizeof s - o, "%s", frags[hegel_draw_int (tc, 0, NFRAGS - 1)]);
      av_push (tc, &a, s);
    }
  }
  /* read() gives 2 events then fails, so "loop forever" runs end */
  fake_open_fail = hegel_draw_bool (tc);
  av_note (tc, &a);

  int rc = run_tool (&a, 2);
  HEGEL_ASSERT (rc == 0 || rc == 1, "exit status %d", rc);
  for (int w = 0; w < fake_nw && w < FAKE_MAXW; w++)
    HEGEL_ASSERT (fake_w[w].component.type < 6 && fake_w[w].component.scope < 3 &&
                  fake_w[w].event < 8, "watch %d out of the name tables: type=%u scope=%u "
                  "event=%u", w, fake_w[w].component.type, fake_w[w].component.scope,
                  fake_w[w].event);
  if (fake_open_fail)
    HEGEL_ASSERT (fake_nw == 0 && fake_enable_calls == 0, "ioctl after failed open");
}

int main (void)
{
  hegel_run_test_n (test_robust, 1000);
  return 0;
}
