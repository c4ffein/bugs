/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* getdelays main() on arbitrary taskstats / cgroupstats replies.
**
** "getdelays -d -i -q [-l] -p 1" or "getdelays -C / " is run end to end:
** the family reply, then 1..3 arbitrary replies (random bytes, or a
** header with a drawn nlmsg_len and attributes with drawn types and
** lengths), then the NLMSG_ERROR that ends the loop.
**
** Robustness: no read outside the 2 KB message template (ASan: it is on
** main's stack), no hang (alarm 3 s: a zero nla_len makes the outer or
** the nested loop spin), no exit other than a clean return.  The kernel is
** the only sender, so failures are hardening issues. */
#include "acct_fake.h"
#include "getdelays.c"
#undef main
#undef printf

static void test_robust (hegel_testcase *tc)
{
  static unsigned char buf[2200];
  int loop = hegel_draw_int (tc, 0, 1), cgroup = hegel_draw_int (tc, 0, 3) == 0;
  int nrep = hegel_draw_int (tc, 1, 3), i;
  char *argv[10];
  int argc = 0;
  volatile int rc = -1;

  acct_reset ();
  acct_queue_family_reply (0x20);
  for (i = 0; i < nrep; i++) {
    size_t len = acct_draw_garbage_reply (tc, buf, sizeof buf, 0x20);
    acct_queue_reply (buf, len);
  }
  argv[argc++] = (char *) "getdelays";
  argv[argc++] = (char *) "-d";
  argv[argc++] = (char *) "-i";
  argv[argc++] = (char *) "-q";
  if (loop)
    argv[argc++] = (char *) "-l";
  if (cgroup) {
    argv[argc++] = (char *) "-C";
    argv[argc++] = (char *) "/";
  } else {
    argv[argc++] = (char *) "-p";
    argv[argc++] = (char *) "1";
  }
  argv[argc] = NULL;

  acct_capture = 1;             /* keep the output in memory, bounded */
  acct_out_len = 0;
  optind = 0;
  alarm (3);
  acct_exit_armed = 1;
  if (setjmp (acct_exit_jb) == 0)
    rc = acct_tool_main (argc, argv);
  acct_exit_armed = 0;
  alarm (0);
  HEGEL_ASSERT (rc == 0, "main exited with code %d", acct_exit_code);
}

int main (void)
{
  hegel_run_test_n (test_robust, 2000);
  return 0;
}
