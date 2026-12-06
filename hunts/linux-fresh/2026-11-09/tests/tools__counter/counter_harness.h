/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Harness for tools/counter/counter_watch_events.c.
**
** The tool is a single main(): it parses -n/-l/-w options (the -w
** sub-options with getsubopt), opens /dev/counter<n>, adds each watch with
** COUNTER_ADD_WATCH_IOCTL, enables events and prints what read() returns.
** We #include the .c with main renamed and open/ioctl/read/close redirected
** to fakes that record the device path and every watch handed to the
** "kernel", so the parsed watch array is observable without a device.
** Every system header the tool uses is included first, so the renaming
** macros only touch the tool's own calls. */
#ifndef COUNTER_HARNESS_H
#define COUNTER_HARNESS_H

#include "hegel_c.h"

#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <unistd.h>
#include <linux/counter.h>
#include <linux/kernel.h>

static int fake_open (const char *path, int flags, ...);
static int fake_ioctl (int fd, unsigned long req, ...);
static ssize_t fake_read (int fd, void *buf, size_t n);
static int fake_close (int fd);

#define open fake_open
#define ioctl fake_ioctl
#define read fake_read
#define close fake_close
#define main counter_watch_events_main
#include "counter_watch_events.c"
#undef main
#undef open
#undef ioctl
#undef read
#undef close

#define FAKE_FD 42
#define FAKE_MAXW 64

static char fake_path[256];
static int fake_open_calls;
static int fake_open_fail;
static struct counter_watch fake_w[FAKE_MAXW];
static int fake_nw;
static int fake_enable_calls;
static int fake_add_after_enable;
static int fake_bad_req;
static int fake_bad_fd;
static int fake_events_left;
static int fake_close_calls;

static int fake_open (const char *path, int flags, ...)
{
  (void) flags;
  fake_open_calls++;
  snprintf (fake_path, sizeof fake_path, "%s", path);
  if (fake_open_fail) {
    errno = ENOENT;
    return -1;
  }
  return FAKE_FD;
}

static int fake_ioctl (int fd, unsigned long req, ...)
{
  if (fd != FAKE_FD)
    fake_bad_fd++;
  if (req == COUNTER_ADD_WATCH_IOCTL) {
    va_list ap;
    va_start (ap, req);
    struct counter_watch *w = va_arg (ap, struct counter_watch *);
    va_end (ap);
    if (fake_enable_calls)
      fake_add_after_enable++;
    if (fake_nw < FAKE_MAXW)
      fake_w[fake_nw] = *w;
    fake_nw++;
    return 0;
  }
  if (req == COUNTER_ENABLE_EVENTS_IOCTL) {
    fake_enable_calls++;
    return 0;
  }
  fake_bad_req++;
  errno = EINVAL;
  return -1;
}

static ssize_t fake_read (int fd, void *buf, size_t n)
{
  if (fd != FAKE_FD)
    fake_bad_fd++;
  if (fake_events_left <= 0 || n < sizeof (struct counter_event) || fake_nw == 0) {
    errno = EIO;
    return -1;
  }
  fake_events_left--;
  struct counter_event ev;
  memset (&ev, 0, sizeof ev);
  ev.timestamp = 1000;
  ev.value = 7;
  ev.watch = fake_w[0];   /* the kernel echoes a registered watch */
  memcpy (buf, &ev, sizeof ev);
  return (ssize_t) sizeof ev;
}

static int fake_close (int fd)
{
  if (fd != FAKE_FD)
    fake_bad_fd++;
  fake_close_calls++;
  return 0;
}

/* ---- argv building (getopt permutes argv, getsubopt writes into it) ---- */

#define MAXARGS 64

struct argv_b {
  int argc;
  char *argv[MAXARGS + 1];
};

static void av_init (struct argv_b *a)
{
  a->argc = 0;
  a->argv[0] = NULL;
}

static void av_push (hegel_testcase *tc, struct argv_b *a, const char *s)
{
  if (a->argc >= MAXARGS)
    return;
  size_t n = strlen (s) + 1;
  char *p = hegel_alloc (tc, n);
  memcpy (p, s, n);
  a->argv[a->argc++] = p;
  a->argv[a->argc] = NULL;
}

static void av_note (hegel_testcase *tc, const struct argv_b *a)
{
  char buf[1024];
  size_t o = 0;
  for (int i = 0; i < a->argc && o + 4 < sizeof buf; i++)
    o += (size_t) snprintf (buf + o, sizeof buf - o, "%s'%s'", i ? " " : "", a->argv[i]);
  hegel_note (tc, buf);
}

/* Run the tool as a fresh process would: getopt state and errno at their
** startup values, fakes reset.  `events` read() calls succeed. */
static int run_tool (struct argv_b *a, int events)
{
  fake_path[0] = 0;
  fake_open_calls = 0;
  fake_nw = 0;
  fake_enable_calls = 0;
  fake_add_after_enable = 0;
  fake_bad_req = 0;
  fake_bad_fd = 0;
  fake_events_left = events;
  fake_close_calls = 0;
  optind = 1;
  opterr = 0;
  errno = 0;
  fflush (stdout);
  return counter_watch_events_main (a->argc, a->argv);
}

/* sub-option vocabulary, in the tool's own tables' order */
static const char *const scope_opt[3] = { "scope_device", "scope_signal", "scope_count" };
static const char *const comp_opt[6] = { "comp_none", "comp_signal", "comp_count",
                                         "comp_function", "comp_synapse_action",
                                         "comp_extension" };
static const char *const evt_opt[8] = { "evt_ovf", "evt_udf", "evt_ovf_udf", "evt_threshold",
                                        "evt_index", "evt_change_of_state", "evt_capture",
                                        "evt_direction_change" };

#endif
