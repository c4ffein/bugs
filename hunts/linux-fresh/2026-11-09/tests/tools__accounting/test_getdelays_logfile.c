/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* getdelays -w: the log file holds the taskstats records received.
**
** getdelays' main() is run end to end on the fake netlink socket:
** "getdelays [-d] [-i] [-q] -p PID -w FILE" with the controller's family
** reply and one kernel-shaped taskstats reply (AGGR_PID { PID, STATS }).
**
** Properties, for any pid, family id and struct taskstats:
**   - main returns 0 without exiting, having sent GETFAMILY then
**     TASKSTATS_CMD_GET with TASKSTATS_CMD_ATTR_PID = pid;
**   - the file holds exactly the STATS payload: sizeof(struct taskstats)
**     bytes, equal to what the kernel sent (it writes na->nla_len bytes
**     from NLA_DATA(na), i.e. the payload plus NLA_HDRLEN bytes past it,
**     which would misalign every later record in the file);
**   - with -d, the CPU count printed is the stats' cpu_count. */
#include "acct_fake.h"
#include "getdelays.c"
#undef main
#undef printf

static void test_logfile (hegel_testcase *tc)
{
  struct taskstats ts;
  struct acct_nl m;
  char path[] = "/tmp/hegel-getdelays-XXXXXX";
  char pidstr[16], *argv[10];
  int argc = 0, fd, rc = -1, pid = hegel_draw_int (tc, 1, 1 << 22);
  uint16_t fam = (uint16_t) hegel_draw_int (tc, GENL_MIN_ID, 0xFFFF);
  int opt_d = hegel_draw_int (tc, 0, 1), opt_i = hegel_draw_int (tc, 0, 1);
  int opt_q = hegel_draw_int (tc, 0, 1);
  unsigned char got[4096];
  ssize_t n;

  acct_draw_taskstats (tc, &ts);
  ts.version = TASKSTATS_VERSION;
  ts.ac_comm[TS_COMM_LEN - 1] = '\0';
  fd = mkstemp (path);
  if (fd < 0) {
    hegel_health_fail ("mkstemp failed");
    return;
  }
  close (fd);

  acct_reset ();
  acct_queue_family_reply (fam);
  acct_build_taskstats (&m, fam, TASKSTATS_TYPE_AGGR_PID, TASKSTATS_TYPE_PID, (uint32_t) pid,
                        &ts, sizeof ts);
  acct_queue_reply (m.buf, m.len);

  snprintf (pidstr, sizeof pidstr, "%d", pid);
  argv[argc++] = (char *) "getdelays";
  if (opt_d) argv[argc++] = (char *) "-d";
  if (opt_i) argv[argc++] = (char *) "-i";
  if (opt_q) argv[argc++] = (char *) "-q";
  argv[argc++] = (char *) "-p";
  argv[argc++] = pidstr;
  argv[argc++] = (char *) "-w";
  argv[argc++] = path;
  argv[argc] = NULL;

  acct_capture = 1;
  acct_out_len = 0;
  acct_out[0] = '\0';
  optind = 0;
  acct_exit_armed = 1;
  if (setjmp (acct_exit_jb) == 0)
    rc = acct_tool_main (argc, argv);
  acct_exit_armed = 0;

  fd = open (path, O_RDONLY);
  n = fd >= 0 ? read (fd, got, sizeof got) : -1;
  if (fd >= 0)
    close (fd);
  unlink (path);

  HEGEL_ASSERT (rc == 0, "main exited (code %d) or returned %d", acct_exit_code, rc);
  HEGEL_ASSERT (acct_nsent >= 2, "%d requests sent", acct_nsent);
  {
    const struct nlmsghdr *req = (const struct nlmsghdr *) acct_sent[1].data;
    const struct nlattr *na = (const struct nlattr *) ((const char *) NLMSG_DATA (req) + GENL_HDRLEN);
    HEGEL_ASSERT (req->nlmsg_type == fam && na->nla_type == TASKSTATS_CMD_ATTR_PID
                  && *(const __u32 *) ((const char *) na + NLA_HDRLEN) == (__u32) pid,
                  "second request is not CMD_GET pid %d to family %u", pid, fam);
  }
  HEGEL_ASSERT (n == (ssize_t) sizeof ts, "log file has %zd bytes for one %zu-byte record", n,
                sizeof ts);
  HEGEL_ASSERT (memcmp (got, &ts, sizeof ts) == 0, "log file record differs from the stats sent");
  if (opt_d) {
    char want[32];
    snprintf (want, sizeof want, "%15llu", (unsigned long long) ts.cpu_count);
    HEGEL_ASSERT (strstr (acct_out, want) != NULL, "-d output lacks cpu_count %s", want);
  }
}

int main (void)
{
  hegel_run_test_n (test_logfile, 300);
  return 0;
}
