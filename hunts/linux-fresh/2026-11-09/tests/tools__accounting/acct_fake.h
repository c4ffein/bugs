/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* In-memory stand-ins for what the tools/accounting programs talk to:
**   - the netlink socket: socket/bind/setsockopt succeed on a fake fd,
**     sendto records each request, recv/recvmsg hand out queued replies
**     (an NLMSG_ERROR reply once the queue is empty, which ends the
**     tools' receive loops);
**   - fopen/access: a table of fake files (fmemopen), so read_psi_stats
**     and read_comm read what the test wrote;
**   - printf: captured into acct_out (or dropped), so output can be checked
**     and robustness runs stay quiet;
**   - exit: longjmps back to the test when armed (parse_args, err()).
** Include this, then the tool's .c, then write the test.  The macros stay
** in force in the test file too. */
#ifndef ACCT_FAKE_H
#define ACCT_FAKE_H

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <getopt.h>
#include <signal.h>
#include <setjmp.h>
#include <time.h>
#include <dirent.h>
#include <ctype.h>
#include <stdbool.h>
#include <stddef.h>
#include <limits.h>
#include <poll.h>
#include <termios.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <sys/wait.h>
#include <linux/netlink.h>
#include <linux/genetlink.h>
#include <linux/taskstats.h>
#include <linux/cgroupstats.h>
#include <linux/acct.h>
#include <linux/kdev_t.h>
#include "hegel_c.h"

/* ---- netlink socket ---- */

#define ACCT_FD        1000
#define ACCT_MAX_MSG   8192
#define ACCT_MAX_QUEUE 8

struct acct_msg { unsigned char data[ACCT_MAX_MSG]; size_t len; };
static struct acct_msg acct_replies[ACCT_MAX_QUEUE];
static int acct_nreplies, acct_next_reply;
static struct acct_msg acct_sent[ACCT_MAX_QUEUE];
static int acct_nsent;

static void acct_reset (void)
{
  acct_nreplies = acct_next_reply = acct_nsent = 0;
}

static void acct_queue_reply (const void *data, size_t len)
{
  if (acct_nreplies >= ACCT_MAX_QUEUE || len > ACCT_MAX_MSG) {
    hegel_health_fail ("acct_queue_reply: queue full or message too big");
    return;
  }
  memcpy (acct_replies[acct_nreplies].data, data, len);
  acct_replies[acct_nreplies].len = len;
  acct_nreplies++;
}

static int acct_socket (int domain, int type, int protocol) { return ACCT_FD; }
static int acct_bind (int fd, const struct sockaddr *a, socklen_t l) { return 0; }
static int acct_setsockopt (int fd, int level, int name, const void *v, socklen_t l) { return 0; }

static ssize_t acct_sendto (int fd, const void *buf, size_t len, int flags,
                            const struct sockaddr *a, socklen_t l)
{
  if (acct_nsent < ACCT_MAX_QUEUE) {
    size_t n = len < ACCT_MAX_MSG ? len : ACCT_MAX_MSG;
    memcpy (acct_sent[acct_nsent].data, buf, n);
    acct_sent[acct_nsent].len = n;
    acct_nsent++;
  }
  return (ssize_t) len;
}

/* the next reply, or an NLMSG_ERROR (-ENODATA) once the queue is empty */
static const struct acct_msg *acct_pop (void)
{
  static struct acct_msg errmsg;
  struct nlmsghdr *h;
  struct nlmsgerr *e;
  if (acct_next_reply < acct_nreplies)
    return &acct_replies[acct_next_reply++];
  memset (&errmsg, 0, sizeof errmsg);
  h = (struct nlmsghdr *) errmsg.data;
  h->nlmsg_len = NLMSG_LENGTH (sizeof (struct nlmsgerr));
  h->nlmsg_type = NLMSG_ERROR;
  e = (struct nlmsgerr *) NLMSG_DATA (h);
  e->error = -ENODATA;
  errmsg.len = h->nlmsg_len;
  return &errmsg;
}

static ssize_t acct_recv (int fd, void *buf, size_t len, int flags)
{
  const struct acct_msg *m = acct_pop ();
  size_t n = m->len < len ? m->len : len;
  memcpy (buf, m->data, n);
  return (ssize_t) n;           /* a datagram socket: the excess is dropped */
}

static ssize_t acct_recvmsg (int fd, struct msghdr *hdr, int flags)
{
  const struct acct_msg *m = acct_pop ();
  size_t cap = hdr->msg_iov[0].iov_len;
  size_t n = m->len < cap ? m->len : cap;
  memcpy (hdr->msg_iov[0].iov_base, m->data, n);
  hdr->msg_flags = m->len > cap ? MSG_TRUNC : 0;
  return (ssize_t) n;
}

/* ---- files ---- */

#define ACCT_MAX_FILES 8
struct acct_file { char path[64]; char *data; size_t len; };
static struct acct_file acct_files[ACCT_MAX_FILES];
static int acct_nfiles;
static int acct_psi_present = 1;

/* data must outlive the open (use hegel_alloc'd or static memory) */
static void acct_add_file (const char *path, char *data, size_t len)
{
  if (acct_nfiles >= ACCT_MAX_FILES) {
    hegel_health_fail ("acct_add_file: table full");
    return;
  }
  snprintf (acct_files[acct_nfiles].path, sizeof acct_files[0].path, "%s", path);
  acct_files[acct_nfiles].data = data;
  acct_files[acct_nfiles].len = len;
  acct_nfiles++;
}

static FILE *acct_fopen (const char *path, const char *mode)
{
  int i;
  for (i = 0; i < acct_nfiles; i++)
    if (strcmp (acct_files[i].path, path) == 0) {
      if (acct_files[i].len == 0)
        return fopen ("/dev/null", mode);
      return fmemopen (acct_files[i].data, acct_files[i].len, mode);
    }
  if (strncmp (path, "/proc/", 6) == 0) {
    errno = ENOENT;
    return NULL;
  }
  return fopen (path, mode);
}

static int acct_access (const char *path, int mode)
{
  if (strcmp (path, "/proc/pressure") == 0)
    return acct_psi_present ? 0 : -1;
  return access (path, mode);
}

/* ---- printf capture ---- */

#define ACCT_OUT_MAX 65536
static char acct_out[ACCT_OUT_MAX];
static size_t acct_out_len;
static int acct_capture;

static int acct_printf (const char *fmt, ...)
{
  va_list ap;
  int n;
  if (!acct_capture)
    return 0;
  va_start (ap, fmt);
  n = vsnprintf (acct_out + acct_out_len, ACCT_OUT_MAX - acct_out_len, fmt, ap);
  va_end (ap);
  if (n > 0)
    acct_out_len += (size_t) n < ACCT_OUT_MAX - acct_out_len ? (size_t) n
                                                             : ACCT_OUT_MAX - 1 - acct_out_len;
  return n;
}

/* ---- exit ---- */

static jmp_buf acct_exit_jb;
static int acct_exit_armed;
static int acct_exit_code;

static void __attribute__ ((noreturn)) acct_exit (int code)
{
  acct_exit_code = code;
  if (acct_exit_armed)
    longjmp (acct_exit_jb, 1);
  _exit (code);
}

#define socket     acct_socket
#define bind       acct_bind
#define setsockopt acct_setsockopt
#define sendto     acct_sendto
#define recv       acct_recv
#define recvmsg    acct_recvmsg
#define fopen      acct_fopen
#define access     acct_access
#define printf     acct_printf
#define exit       acct_exit
#define main       acct_tool_main

/* ---- building netlink replies ---- */

struct acct_nl { unsigned char buf[ACCT_MAX_MSG]; size_t len; };

/* nlmsghdr + genlmsghdr; attributes follow at GENLMSG_DATA */
static void acct_nl_begin (struct acct_nl *m, uint16_t type)
{
  struct nlmsghdr *h = (struct nlmsghdr *) m->buf;
  struct genlmsghdr *g;
  memset (m, 0, sizeof *m);
  h->nlmsg_type = type;
  g = (struct genlmsghdr *) NLMSG_DATA (h);
  g->cmd = TASKSTATS_CMD_NEW;
  g->version = TASKSTATS_GENL_VERSION;
  m->len = NLMSG_LENGTH (GENL_HDRLEN);
}

/* append one attribute (payload copied, padded to 4); returns its offset */
static size_t acct_nl_put (struct acct_nl *m, uint16_t type, const void *data, size_t dlen)
{
  size_t off = m->len;
  struct nlattr *na = (struct nlattr *) (m->buf + off);
  na->nla_type = type;
  na->nla_len = (uint16_t) (NLA_HDRLEN + dlen);
  if (dlen)
    memcpy (m->buf + off + NLA_HDRLEN, data, dlen);
  m->len = off + NLA_ALIGN (NLA_HDRLEN + dlen);
  return off;
}

/* open a nested attribute; close it with acct_nl_nest_end */
static size_t acct_nl_nest_begin (struct acct_nl *m, uint16_t type)
{
  return acct_nl_put (m, type, NULL, 0);
}

static void acct_nl_nest_end (struct acct_nl *m, size_t off)
{
  struct nlattr *na = (struct nlattr *) (m->buf + off);
  na->nla_len = (uint16_t) (m->len - off);
}

static void acct_nl_end (struct acct_nl *m)
{
  ((struct nlmsghdr *) m->buf)->nlmsg_len = (uint32_t) m->len;
}

/* The generic-netlink controller's answer to CTRL_CMD_GETFAMILY:
** FAMILY_NAME first, FAMILY_ID second (what get_family_id expects). */
static void acct_queue_family_reply (uint16_t id)
{
  struct acct_nl m;
  acct_nl_begin (&m, GENL_ID_CTRL);
  acct_nl_put (&m, CTRL_ATTR_FAMILY_NAME, TASKSTATS_GENL_NAME, sizeof TASKSTATS_GENL_NAME);
  acct_nl_put (&m, CTRL_ATTR_FAMILY_ID, &id, sizeof id);
  acct_nl_end (&m);
  acct_queue_reply (m.buf, m.len);
}

/* A taskstats reply: AGGR_PID { PID, STATS[stats_len bytes of *ts] }. */
static void acct_build_taskstats (struct acct_nl *m, uint16_t family, uint16_t aggr_type,
                                  uint16_t id_type, uint32_t pid, const struct taskstats *ts,
                                  size_t stats_len)
{
  size_t nest;
  acct_nl_begin (m, family);
  nest = acct_nl_nest_begin (m, aggr_type);
  acct_nl_put (m, id_type, &pid, sizeof pid);
  acct_nl_put (m, TASKSTATS_TYPE_STATS, ts, stats_len);
  acct_nl_nest_end (m, nest);
  acct_nl_end (m);
}

/* Fill every byte of a taskstats from the test case. */
static void acct_draw_taskstats (hegel_testcase *tc, struct taskstats *ts)
{
  hegel_draw_bytes (tc, sizeof *ts, sizeof *ts, (uint8_t *) ts, sizeof *ts);
}

/* Arbitrary netlink-ish bytes: a header with a drawn nlmsg_len (often the
** real length), then attributes with drawn types / lengths (0 and lengths
** past the end included), then raw bytes. */
static size_t acct_draw_garbage_reply (hegel_testcase *tc, unsigned char *buf, size_t cap,
                                       uint16_t family)
{
  struct nlmsghdr *h = (struct nlmsghdr *) buf;
  size_t len, off;
  int nattr, i;
  memset (buf, 0, cap);
  if (hegel_draw_int (tc, 0, 3) == 0) {         /* fully random */
    len = (size_t) hegel_draw_bytes (tc, 0, (int) cap, buf, (int) cap);
    return len;
  }
  h->nlmsg_type = hegel_draw_int (tc, 0, 3) ? family : (uint16_t) hegel_draw_int (tc, 0, 0xFFFF);
  off = NLMSG_LENGTH (GENL_HDRLEN);
  nattr = hegel_draw_int (tc, 0, 6);
  for (i = 0; i < nattr && off + NLA_HDRLEN <= cap; i++) {
    struct nlattr *na = (struct nlattr *) (buf + off);
    int dlen = hegel_draw_int (tc, 0, 64);
    static const uint16_t types[] = { TASKSTATS_TYPE_AGGR_PID, TASKSTATS_TYPE_AGGR_TGID,
                                      TASKSTATS_TYPE_PID, TASKSTATS_TYPE_STATS,
                                      TASKSTATS_TYPE_NULL, CGROUPSTATS_TYPE_CGROUP_STATS };
    na->nla_type = types[hegel_draw_int (tc, 0, 5)];
    switch (hegel_draw_int (tc, 0, 3)) {
    case 0: na->nla_len = 0; break;
    case 1: na->nla_len = (uint16_t) hegel_draw_int (tc, 0, 0xFFFF); break;
    default: na->nla_len = (uint16_t) (NLA_HDRLEN + dlen); break;
    }
    if (off + NLA_HDRLEN + (size_t) dlen > cap)
      break;
    hegel_draw_bytes (tc, dlen, dlen, buf + off + NLA_HDRLEN, dlen);
    off += NLA_ALIGN (NLA_HDRLEN + (size_t) dlen);
  }
  if (off > cap)
    off = cap;
  len = off;
  h->nlmsg_len = hegel_draw_int (tc, 0, 2) ? (uint32_t) len
                                           : (uint32_t) hegel_draw_u64 (tc, 0, 0xFFFFFFFFu);
  return len;
}

#endif
