/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* at73c213 mixer: starting from the register image the driver itself
** leaves after chip init (what userspace sees first), and after any
** sequence of in-range puts, EVERY control reads back a value inside the
** range its info callback declares (and 0/1 for boolean controls).  A
** control whose initial or reachable state lies outside its declared range
** confuses alsamixer & co. (and fails the core's write validation when the
** value is written back). */
#include "at73_harness.h"

static void check_all_in_range (hegel_testcase *tc, struct snd_kcontrol *k, int after_op)
{
  int i;
  for (i = 0; i < AT73_NCTL; i++) {
    const struct snd_kcontrol_new *n = &snd_at73c213_controls[i];
    struct snd_ctl_elem_info info;
    struct snd_ctl_elem_value g;
    unsigned int c;
    memset (&info, 0, sizeof info);
    memset (&g, 0, sizeof g);
    n->info (&k[i], &info);
    n->get (&k[i], &g);
    for (c = 0; c < info.count; c++) {
      long x = g.value.integer.value[c];
      HEGEL_ASSERT (x >= info.value.integer.min && x <= info.value.integer.max,
                    "after op %d: '%s'[%u] reads %ld, outside its declared range [%ld, %ld]",
                    after_op, n->name, c, x, info.value.integer.min, info.value.integer.max);
    }
  }
  (void) tc;
}

static void test_ranges (hegel_testcase *tc)
{
  struct snd_kcontrol k[AT73_NCTL];
  int nops, op;

  at73_world_reset ();
  at73_mixer_chip (tc, k, AT73_IMG_POST_INIT);
  check_all_in_range (tc, k, -1);

  nops = hegel_draw_int (tc, 0, 20);
  for (op = 0; op < nops; op++) {
    int i = hegel_draw_int (tc, 0, AT73_NCTL - 1);
    const struct snd_kcontrol_new *n = &snd_at73c213_controls[i];
    struct snd_ctl_elem_info info;
    struct snd_ctl_elem_value v;
    unsigned int c;
    char buf[160];

    memset (&info, 0, sizeof info);
    memset (&v, 0, sizeof v);
    n->info (&k[i], &info);
    for (c = 0; c < info.count; c++)
      v.value.integer.value[c] = (long) hegel_draw_i64 (tc, info.value.integer.min,
                                                        info.value.integer.max);
    snprintf (buf, sizeof buf, "op %d: put '%s' = {%ld, %ld}", op, n->name,
              v.value.integer.value[0], v.value.integer.value[1]);
    hegel_note (tc, buf);
    n->put (&k[i], &v);
    check_all_in_range (tc, k, op);
  }
}

int main (void)
{
  hegel_run_test_n (test_ranges, 500);
  return 0;
}
