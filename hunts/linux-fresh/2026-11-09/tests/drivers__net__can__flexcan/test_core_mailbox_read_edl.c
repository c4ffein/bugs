/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Robustness variant of test_core_mailbox_read.c: the mailbox's EDL bit may
** be set although the interface is not in CAN-FD mode (mb_size 16: 8 payload
** bytes).  Property: flexcan_mailbox_read() still reads only inside mailbox
** n's own mb_size bytes (it must not take a 64-byte FD payload out of a
** 16-byte classic mailbox, i.e. out of the neighbouring mailboxes or past
** regs->mb).  Needs the device to report EDL with FDEN clear, so a failure
** here is a hardening issue, not a reachable-with-good-hardware bug. */
#define KH_HOSTILE_EDL 1
#define KH_NO_MAIN 1
#include "test_core_mailbox_read.c"

int main (void)
{
  hegel_run_test_n (test_mailbox_read, 1000);
  return 0;
}
