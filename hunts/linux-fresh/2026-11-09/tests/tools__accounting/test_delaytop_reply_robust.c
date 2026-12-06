/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* delaytop's three netlink reply parsers on arbitrary replies:
** get_family_id(), fetch_and_fill_task_info(), get_container_stats().
**
** They walk attributes by nla_len and the message by nlmsg_len without
** checking either against the bytes recv() returned or the buffer.
** Robustness, for any reply (fully random, or a header with a drawn
** nlmsg_len and attributes with drawn types and lengths, 0 and past-the-
** end included):
**   - no read outside the receive buffers (ASan);
**   - termination: each parser returns within 2 s (alarm -> SIGALRM);
**   - at most one task recorded per reply.
** The kernel is the only sender on this socket, so a failure here is a
** hardening issue (a zero nla_len, which the kernel never emits, spins
** forever), not a remotely reachable one. */
#include "acct_fake.h"
#include "delaytop.c"
#undef main
#undef exit
#undef printf

static void test_reply_robust (hegel_testcase *tc)
{
  static unsigned char buf[2048];
  int which = hegel_draw_int (tc, 0, 2);
  size_t len;
  char note[64];

  acct_reset ();
  len = acct_draw_garbage_reply (tc, buf, which == 0 ? 300 : sizeof buf,
                                 which == 0 ? GENL_ID_CTRL : 0x20);
  acct_queue_reply (buf, len);
  snprintf (note, sizeof note, "parser %d, reply %zu bytes, nlmsg_len %u", which, len,
            len >= 4 ? ((struct nlmsghdr *) buf)->nlmsg_len : 0);
  hegel_note (tc, note);

  nl_sd = ACCT_FD;
  family_id = 0x20;
  task_count = 0;
  alarm (2);
  if (which == 0) {
    (void) get_family_id (nl_sd);
  } else if (which == 1) {
    fetch_and_fill_task_info (1234, "robust");
    HEGEL_ASSERT (task_count <= 1, "task_count %d from one reply", task_count);
  } else {
    cfg.container_path = (char *) "/";
    get_container_stats ();
  }
  alarm (0);
}

int main (void)
{
  hegel_run_test_n (test_reply_robust, 2000);
  return 0;
}
