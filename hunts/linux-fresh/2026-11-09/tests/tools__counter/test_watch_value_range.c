/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* counter_watch_events numeric sub-options and -n: no silent misreading.
** struct counter_watch keeps channel, component.id and component.parent in
** __u8 fields; the tool converts chan=/id=/parent= with strtoul and stores
** the result unchecked (and only tests errno, which strtoul leaves alone for
** "", "abc" or "12x").  Property: for a value the field cannot hold
** (>= 256, negative) or that is not a number, the tool either refuses to
** run (non-zero exit, no watch added) or adds a watch holding exactly the
** value asked for.  Same for -n: the tool opens /dev/counter<n> for the n
** given, or refuses.  One assert per class, so each shrinks on its own. */
#include "counter_harness.h"

static const char *const fields[3] = { "chan", "id", "parent" };

static void test_range (hegel_testcase *tc)
{
  struct argv_b a;
  av_init (&a);
  av_push (tc, &a, "counter_watch_events");
  av_push (tc, &a, "-l");
  av_push (tc, &a, "1");
  int which = hegel_draw_int (tc, 0, 3);    /* 3: -n */
  int cls = hegel_draw_int (tc, 0, 2);      /* 0 too big, 1 negative, 2 not a number */
  char val[64];
  long long want = 0;
  if (cls == 0) {
    want = hegel_draw_i64 (tc, which == 3 ? 2147483648LL : 256, 99999999999LL);
    snprintf (val, sizeof val, "%lld", want);
  } else if (cls == 1) {
    want = -hegel_draw_i64 (tc, 1, 100000);
    snprintf (val, sizeof val, "%lld", want);
  } else {
    static const char *const junk[] = { "", "abc", "12x", "0x10", " ", "1.5", "--" };
    int j = hegel_draw_int (tc, 0, (int) (sizeof junk / sizeof junk[0]) - 1);
    snprintf (val, sizeof val, "%s", junk[j]);
  }
  char opt[96];
  if (which == 3) {
    av_push (tc, &a, "-n");
    av_push (tc, &a, val);
  } else {
    snprintf (opt, sizeof opt, "comp_count,%s=%s", fields[which], val);
    av_push (tc, &a, "-w");
    av_push (tc, &a, opt);
  }
  av_note (tc, &a);

  int rc = run_tool (&a, 1);
  bool refused = rc != 0 && fake_nw == 0;

  if (which == 3) {
    char want_path[64];
    snprintf (want_path, sizeof want_path, "/dev/counter%s", val);
    bool exact = rc == 0 && cls != 2 && strcmp (fake_path, want_path) == 0;
    if (cls == 2)
      HEGEL_ASSERT (refused, "-n '%s' (not a number) accepted, opened '%s'", val, fake_path);
    else
      HEGEL_ASSERT (refused || exact, "-n %s accepted, but opened '%s'", val, fake_path);
    return;
  }
  unsigned got = 0;
  if (fake_nw > 0)
    got = which == 0 ? fake_w[0].channel : which == 1 ? fake_w[0].component.id
                                                        : fake_w[0].component.parent;
  bool exact = rc == 0 && fake_nw == 1 && cls != 2 && (long long) got == want;
  if (cls == 0)
    HEGEL_ASSERT (refused || exact, "%s=%s (does not fit __u8) accepted as %u",
                  fields[which], val, got);
  else if (cls == 1)
    HEGEL_ASSERT (refused || exact, "%s=%s (negative) accepted as %u", fields[which], val, got);
  else
    HEGEL_ASSERT (refused, "%s='%s' (not a number) accepted as %u", fields[which], val, got);
}

int main (void)
{
  hegel_run_test_n (test_range, 500);
  return 0;
}
