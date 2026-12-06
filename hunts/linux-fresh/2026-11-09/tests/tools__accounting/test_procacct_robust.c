/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* procacct: handle_aggr() and main() on arbitrary attributes.
**
** Run 1: handle_aggr() on an AGGR attribute whose header and nested
** attributes are drawn (types from the taskstats set, lengths 0, exact or
** arbitrary), copied into a heap buffer of exactly the bytes the "kernel"
** sent.  Robustness: it reads nothing past those bytes (ASan), stops
** within 2 s (a zero nested nla_len never advances len2), and never
** exits.  A STATS attribute shorter than struct taskstats is part of the
** space: print_procacct then reads fields the attribute does not hold.
** Run 2: main() ("procacct") on the family reply, 1..3 arbitrary replies,
** then the NLMSG_ERROR that ends its loop: no out-of-bounds read of the
** message template, no hang (3 s), clean return. */
#include "acct_fake.h"
#include "procacct.c"
#undef main
#undef printf

static void test_aggr_robust (hegel_testcase *tc)
{
  int total = hegel_draw_int (tc, NLA_HDRLEN, 1200);
  unsigned char *buf = calloc (1, (size_t) total);   /* exact size: ASan sees the end */
  struct nlattr *outer = (struct nlattr *) buf;
  int off = NLA_HDRLEN, mother = hegel_draw_int (tc, 0, 1) ? TASKSTATS_TYPE_AGGR_PID
                                                            : TASKSTATS_TYPE_AGGR_TGID;
  static const uint16_t types[] = { TASKSTATS_TYPE_PID, TASKSTATS_TYPE_TGID, TASKSTATS_TYPE_STATS,
                                    TASKSTATS_TYPE_NULL, 0, 77 };
  char note[64];

  while (off + NLA_HDRLEN <= total && hegel_draw_int (tc, 0, 4) != 0) {
    struct nlattr *na = (struct nlattr *) (buf + off);
    int room = total - off - NLA_HDRLEN;
    int dlen = hegel_draw_int (tc, 0, room);
    na->nla_type = types[hegel_draw_int (tc, 0, 5)];
    switch (hegel_draw_int (tc, 0, 3)) {
    case 0: na->nla_len = 0; break;
    case 1: na->nla_len = (uint16_t) hegel_draw_int (tc, 0, 0xFFFF); break;
    default: na->nla_len = (uint16_t) (NLA_HDRLEN + dlen); break;
    }
    if (dlen)
      hegel_draw_bytes (tc, dlen, dlen, buf + off + NLA_HDRLEN, dlen);
    off += NLA_ALIGN (NLA_HDRLEN + dlen);
  }
  outer->nla_type = (uint16_t) mother;
  outer->nla_len = hegel_draw_int (tc, 0, 3) ? (uint16_t) (off < total ? off : total)
                                             : (uint16_t) hegel_draw_int (tc, 0, 0xFFFF);
  snprintf (note, sizeof note, "%d bytes, outer nla_len %u", total, outer->nla_len);
  hegel_note (tc, note);

  acct_capture = 1;
  acct_out_len = 0;
  alarm (2);
  acct_exit_armed = 1;
  if (setjmp (acct_exit_jb) == 0)
    handle_aggr (mother, outer, 0);
  else
    HEGEL_ASSERT (0, "handle_aggr exited with code %d", acct_exit_code);
  acct_exit_armed = 0;
  alarm (0);
  free (buf);
}

static void test_main_robust (hegel_testcase *tc)
{
  static unsigned char buf[2200];
  int nrep = hegel_draw_int (tc, 1, 3), i;
  char *argv[] = { (char *) "procacct", NULL };
  volatile int rc = -1;

  acct_reset ();
  acct_queue_family_reply (0x20);
  for (i = 0; i < nrep; i++) {
    size_t len = acct_draw_garbage_reply (tc, buf, sizeof buf, 0x20);
    acct_queue_reply (buf, len);
  }
  acct_capture = 1;
  acct_out_len = 0;
  optind = 0;
  alarm (3);
  acct_exit_armed = 1;
  if (setjmp (acct_exit_jb) == 0)
    rc = acct_tool_main (1, argv);
  acct_exit_armed = 0;
  alarm (0);
  HEGEL_ASSERT (rc == 0, "main exited with code %d", acct_exit_code);
}

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_aggr_robust, 2000);
  rc |= hegel_run_test_result_n (test_main_robust, 1000);
  return rc;
}
