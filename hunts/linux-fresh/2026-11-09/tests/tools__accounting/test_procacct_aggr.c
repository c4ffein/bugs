/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* procacct: handle_aggr() / print_procacct() on kernel-shaped AGGR
** attributes, and the -w log file.
**
** Run 1 (output), for any struct taskstats, version 1..20, AGGR_PID or
** AGGR_TGID, PID/TGID before or after STATS:
**   - AGGR_PID prints exactly one record line, AGGR_TGID none;
**   - the line carries pid=ac_pid, uid=ac_uid, wall=ac_etime,
**     cpu=ac_utime+ac_stime, comm=ac_comm; the first letter is 'P' (AGROUP)
**     or 'T' from version 12 on, '?' before; tgid / gwall / dev / inode
**     are 0 before version 12.
** Run 2 (log file): the bytes written for the STATS attribute are exactly
** its payload (handle_aggr writes na->nla_len bytes from NLA_DATA(na),
** NLA_HDRLEN more than the payload). */
#include "acct_fake.h"
#include "procacct.c"
#undef main
#undef exit
#undef printf

static int check_file;

static void test_aggr (hegel_testcase *tc)
{
  struct taskstats ts;
  struct acct_nl m;
  int tgid_aggr = hegel_draw_int (tc, 0, 1), id_first = hegel_draw_int (tc, 0, 1);
  uint32_t id = (uint32_t) hegel_draw_int (tc, 1, 1 << 22);
  size_t nest;
  int v, fd = 0;
  char path[] = "/tmp/hegel-procacct-XXXXXX";
  char want[160];

  acct_draw_taskstats (tc, &ts);
  v = hegel_draw_int (tc, 1, 20);
  ts.version = (uint16_t) v;
  ts.ac_comm[hegel_draw_int (tc, 0, TS_COMM_LEN - 1)] = '\0';
  {
    int k;                      /* one record per line: no newline in comm */
    for (k = 0; k < TS_COMM_LEN; k++)
      if (ts.ac_comm[k] == '\n')
        ts.ac_comm[k] = '_';
  }

  acct_nl_begin (&m, 0x20);
  nest = acct_nl_nest_begin (&m, tgid_aggr ? TASKSTATS_TYPE_AGGR_TGID : TASKSTATS_TYPE_AGGR_PID);
  if (id_first)
    acct_nl_put (&m, tgid_aggr ? TASKSTATS_TYPE_TGID : TASKSTATS_TYPE_PID, &id, sizeof id);
  acct_nl_put (&m, TASKSTATS_TYPE_STATS, &ts, sizeof ts);
  if (!id_first)
    acct_nl_put (&m, tgid_aggr ? TASKSTATS_TYPE_TGID : TASKSTATS_TYPE_PID, &id, sizeof id);
  acct_nl_nest_end (&m, nest);
  acct_nl_end (&m);

  if (check_file) {
    fd = mkstemp (path);
    if (fd < 0) {
      hegel_health_fail ("mkstemp failed");
      return;
    }
  }
  acct_capture = 1;
  acct_out_len = 0;
  acct_out[0] = '\0';
  handle_aggr (tgid_aggr ? TASKSTATS_TYPE_AGGR_TGID : TASKSTATS_TYPE_AGGR_PID,
               (struct nlattr *) (m.buf + nest), fd);

  if (check_file) {
    struct stat st;
    int ok = fstat (fd, &st) == 0;
    unsigned char got[2048];
    ssize_t n;
    lseek (fd, 0, SEEK_SET);
    n = read (fd, got, sizeof got);
    close (fd);
    unlink (path);
    HEGEL_ASSERT (ok && n == (ssize_t) sizeof ts, "log has %zd bytes for one %zu-byte record", n,
                  sizeof ts);
    HEGEL_ASSERT (memcmp (got, &ts, sizeof ts) == 0, "log record differs from the stats");
    return;
  }

  if (tgid_aggr) {
    HEGEL_ASSERT (acct_out_len == 0, "AGGR_TGID printed '%s'", acct_out);
    return;
  }
  {
    char first = v >= 12 ? (ts.ac_flag & AGROUP ? 'P' : 'T') : '?';
    HEGEL_ASSERT (acct_out[0] == first, "record letter '%c', want '%c' (version %d flag %#x)",
                  acct_out[0], first, v, ts.ac_flag);
  }
  snprintf (want, sizeof want, " pid=%lu tgid=%lu uid=%lu wall=%llu ", (unsigned long) ts.ac_pid,
            (unsigned long) (v >= 12 ? ts.ac_tgid : 0), (unsigned long) ts.ac_uid,
            (unsigned long long) ts.ac_etime);
  HEGEL_ASSERT (strstr (acct_out, want) != NULL, "line '%s' lacks '%s'", acct_out, want);
  snprintf (want, sizeof want, " cpu=%llu ", (unsigned long long) (ts.ac_utime + ts.ac_stime));
  HEGEL_ASSERT (strstr (acct_out, want) != NULL, "line lacks '%s'", want);
  if (v < 12)
    HEGEL_ASSERT (strstr (acct_out, " gwall=0 ") && strstr (acct_out, " dev=0:0 inode=0 "),
                  "pre-12 fields not zeroed: '%s'", acct_out);
  snprintf (want, sizeof want, " comm=%s\n", ts.ac_comm);
  HEGEL_ASSERT (strstr (acct_out, want) != NULL, "line lacks '%s'", want);
  HEGEL_ASSERT (strchr (acct_out, '\n') == acct_out + acct_out_len - 1, "more than one line");
}

int main (void)
{
  int rc = 0;
  check_file = 0;
  rc |= hegel_run_test_result_n (test_aggr, 1000);
  check_file = 1;
  rc |= hegel_run_test_result_n (test_aggr, 300);
  return rc;
}
