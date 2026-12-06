/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* delaytop: fetch_and_fill_task_info() on well-formed taskstats replies.
**
** For any pid, comm, family id and struct taskstats (every byte drawn),
** in a reply shaped like the kernel's (AGGR_PID { PID, STATS }), with
** optional TASKSTATS_TYPE_NULL attributes before / inside the nest and
** PID / STATS in either order:
**   - the request it sent is TASKSTATS_CMD_GET to the family, carrying
**     TASKSTATS_CMD_ATTR_PID = pid;
**   - exactly one task is recorded, with pid / tgid = pid, command = the
**     first 15 bytes of comm (NUL-terminated), every count / total copied
**     from the stats, and mem_* = the sum of the five memory delays. */
#include "acct_fake.h"
#include "delaytop.c"
#undef main
#undef exit
#undef printf

static void test_taskstats (hegel_testcase *tc)
{
  struct taskstats ts;
  struct acct_nl m;
  char comm[32];
  int pid = hegel_draw_int (tc, 1, INT_MAX);
  uint16_t fam = (uint16_t) hegel_draw_int (tc, GENL_MIN_ID, 0xFFFF);
  int pid_first = hegel_draw_int (tc, 0, 1);
  int null_outer = hegel_draw_int (tc, 0, 1), null_inner = hegel_draw_int (tc, 0, 1);
  size_t nest;
  struct task_info *t;
  const struct nlmsghdr *req;
  const struct nlattr *rna;

  hegel_draw_text (tc, 0, 30, comm, sizeof comm);
  acct_draw_taskstats (tc, &ts);
  acct_reset ();

  acct_nl_begin (&m, fam);
  if (null_outer)
    acct_nl_put (&m, TASKSTATS_TYPE_NULL, NULL, 0);
  nest = acct_nl_nest_begin (&m, TASKSTATS_TYPE_AGGR_PID);
  if (null_inner)
    acct_nl_put (&m, TASKSTATS_TYPE_NULL, NULL, 0);
  if (pid_first)
    acct_nl_put (&m, TASKSTATS_TYPE_PID, &pid, sizeof pid);
  acct_nl_put (&m, TASKSTATS_TYPE_STATS, &ts, sizeof ts);
  if (!pid_first)
    acct_nl_put (&m, TASKSTATS_TYPE_PID, &pid, sizeof pid);
  acct_nl_nest_end (&m, nest);
  acct_nl_end (&m);
  acct_queue_reply (m.buf, m.len);

  nl_sd = ACCT_FD;
  family_id = fam;
  task_count = 0;
  memset (tasks, 0x77, sizeof tasks[0]);
  fetch_and_fill_task_info (pid, comm);

  HEGEL_ASSERT (acct_nsent == 1, "%d requests sent", acct_nsent);
  req = (const struct nlmsghdr *) acct_sent[0].data;
  rna = (const struct nlattr *) ((const char *) NLMSG_DATA (req) + GENL_HDRLEN);
  HEGEL_ASSERT (req->nlmsg_type == fam, "request to family %u, not %u", req->nlmsg_type, fam);
  HEGEL_ASSERT (((const struct genlmsghdr *) NLMSG_DATA (req))->cmd == TASKSTATS_CMD_GET,
                "request command");
  HEGEL_ASSERT (rna->nla_type == TASKSTATS_CMD_ATTR_PID && rna->nla_len == NLA_HDRLEN + 4
                && *(const int *) ((const char *) rna + NLA_HDRLEN) == pid, "request attribute");

  HEGEL_ASSERT (task_count == 1, "task_count %d after one reply", task_count);
  t = &tasks[0];
  HEGEL_ASSERT (t->pid == pid && t->tgid == pid, "pid %d tgid %d, want %d", t->pid, t->tgid, pid);
  HEGEL_ASSERT (strncmp (t->command, comm, TASK_COMM_LEN - 1) == 0
                && t->command[TASK_COMM_LEN - 1] == '\0', "command '%.16s' for comm '%s'",
                t->command, comm);
#define SAME(f) HEGEL_ASSERT (t->f == ts.f, #f ": %llu, stats say %llu", \
                              (unsigned long long) t->f, (unsigned long long) ts.f)
  SAME (cpu_count); SAME (cpu_delay_total); SAME (blkio_count); SAME (blkio_delay_total);
  SAME (swapin_count); SAME (swapin_delay_total); SAME (freepages_count);
  SAME (freepages_delay_total); SAME (thrashing_count); SAME (thrashing_delay_total);
  SAME (compact_count); SAME (compact_delay_total); SAME (wpcopy_count);
  SAME (wpcopy_delay_total); SAME (irq_count); SAME (irq_delay_total);
#undef SAME
  HEGEL_ASSERT (t->mem_count == (unsigned long long) ts.swapin_count + ts.freepages_count
                + ts.thrashing_count + ts.compact_count + ts.wpcopy_count, "mem_count");
  HEGEL_ASSERT (t->mem_delay_total == (unsigned long long) ts.swapin_delay_total
                + ts.freepages_delay_total + ts.thrashing_delay_total + ts.compact_delay_total
                + ts.wpcopy_delay_total, "mem_delay_total");
}

int main (void)
{
  hegel_run_test_n (test_taskstats, 1000);
  return 0;
}
