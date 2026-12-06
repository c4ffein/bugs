/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein */

/* xterm, the real one: the unmodified binary, on a display nobody sees.
**
** xterm's emulator is its Xt widget (the parser draws as it goes), so there
** is no library to link.  Instead one Xvfb (an X server with no screen) and
** one xterm are started per test binary; the xterm runs xterm_feed, which
** serves one request per test case over two fifos and reads the screen back
** through xterm's own reports (see xterm_feed.c).  About 1 ms a case.
**
** Everything is private to the run: a mkdtemp directory with the fifos, an
** X authority file with a fresh cookie (only this process and its xterm can
** talk to the display) and HOME, so no ~/.Xdefaults reaches the xterm; the
** class name is not XTerm, so no app-defaults file does either.  Xvfb picks
** a free display itself (-displayfd) and exits with its last client
** (-terminate), the xterm exits with xterm_feed, and xterm_feed with us.
**
** Fork mode: test cases run in forked children, one at a time, and use the
** fifos they inherited; the parent only starts and stops the pair.
**
** Environment: HEGEL_XTERM and HEGEL_XVFB (the binaries, default "xterm"
** and "Xvfb"), HEGEL_XTERM_FEED (the helper, default: the path compiled
** in), HEGEL_XTERM_TRACE (set: requests and replies go to stderr). */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "term.h"

#ifndef TERM_XTERM_FEED
#define TERM_XTERM_FEED "xterm_feed"
#endif

#define START_TIMEOUT_MS 15000
#define REPLY_TIMEOUT_MS 5000

extern char ** environ;

static char  workdir[64], req_path[96], rep_path[96], auth_path[96], log_path[96];
static pid_t owner, xvfb, xterm;
static int   req_fd = -1, rep_fd = -1, trace, quiet, answered;

/* Unread bytes of the reply fifo.  Per process: a forked case starts with
** whatever its parent had, which is stale by then. */
static char   rbuf[8192];
static size_t rlen;
static pid_t  rbuf_pid;

/* ---- start --------------------------------------------------------------- */

/* An X authority file with one MIT-MAGIC-COOKIE-1 entry that matches any
** display (family FamilyWild): what `xauth add` would write. */
static int write_authority (void) {
  static const char name[] = "MIT-MAGIC-COOKIE-1";
  unsigned char     entry[64], cookie[16];
  size_t            len = 0;
  int               fd;

  if (getrandom (cookie, sizeof cookie, 0) != (ssize_t) sizeof cookie)
    return -1;
  entry[len++] = 0xff;                  /* family: wild */
  entry[len++] = 0xff;
  entry[len++] = 0;                     /* address: empty */
  entry[len++] = 0;
  entry[len++] = 0;                     /* display number: empty */
  entry[len++] = 0;
  entry[len++] = 0;
  entry[len++] = (unsigned char) (sizeof name - 1);
  memcpy (entry + len, name, sizeof name - 1);
  len += sizeof name - 1;
  entry[len++] = 0;
  entry[len++] = sizeof cookie;
  memcpy (entry + len, cookie, sizeof cookie);
  len += sizeof cookie;

  fd = open (auth_path, O_WRONLY | O_CREAT | O_EXCL, 0600);
  if (fd < 0)
    return -1;
  if (write (fd, entry, len) != (ssize_t) len) {
    close (fd);
    return -1;
  }
  return close (fd);
}

/* The environment of the X programs: ours, without what would point them at
** another display or at the user's X resources. */
static char ** make_env (const char * display) {
  static const char * const drop[] = { "DISPLAY=", "XAUTHORITY=", "HOME=", "XENVIRONMENT=",
                                       "XAPPLRESDIR=", "XFILESEARCHPATH=", "XUSERFILESEARCHPATH=",
                                       "WINDOWID=", "TERM=", NULL };
  static char         vars[3][128];
  size_t              n = 0, k = 0;
  char **             e;

  while (environ[n] != NULL)
    n++;
  e = malloc ((n + 4) * sizeof *e);
  if (e == NULL)
    return NULL;
  for (size_t i = 0; i < n; i++) {
    int keep = 1;
    for (int d = 0; drop[d] != NULL; d++)
      if (strncmp (environ[i], drop[d], strlen (drop[d])) == 0)
        keep = 0;
    if (keep)
      e[k++] = environ[i];
  }
  snprintf (vars[0], sizeof vars[0], "DISPLAY=:%s", display);
  snprintf (vars[1], sizeof vars[1], "XAUTHORITY=%s", auth_path);
  snprintf (vars[2], sizeof vars[2], "HOME=%s", workdir);
  e[k++] = vars[0];
  e[k++] = vars[1];
  e[k++] = vars[2];
  e[k] = NULL;
  return e;
}

/* Start a program with stdin from /dev/null and stdout, stderr appended to
** the run's log; `extra`, when not -1, becomes its descriptor 3. */
static pid_t spawn (const char * bin, const char ** argv, char ** env, int extra) {
  posix_spawn_file_actions_t fa;
  pid_t                      pid;

  posix_spawn_file_actions_init (&fa);
  posix_spawn_file_actions_addopen (&fa, 0, "/dev/null", O_RDONLY, 0);
  posix_spawn_file_actions_addopen (&fa, 1, log_path, O_WRONLY | O_CREAT | O_APPEND, 0600);
  posix_spawn_file_actions_adddup2 (&fa, 1, 2);
  if (extra >= 0)
    posix_spawn_file_actions_adddup2 (&fa, extra, 3);
  if (posix_spawnp (&pid, bin, &fa, NULL, (char * const *) argv, env) != 0)
    pid = 0;
  posix_spawn_file_actions_destroy (&fa);
  return pid;
}

static void reap (pid_t pid, int sig) {
  if (pid <= 0)
    return;
  for (int round = 0; round < 2; round++) {
    for (int i = 0; i < 100; i++) {
      if (waitpid (pid, NULL, WNOHANG) != 0)
        return;
      usleep (10000);
    }
    kill (pid, round == 0 ? sig : SIGKILL);
  }
  waitpid (pid, NULL, 0);
}

static void tear_down (void) {
  if (xterm > 0)
    kill (xterm, SIGHUP);
  reap (xterm, SIGKILL);
  reap (xvfb, SIGTERM);                 /* normally gone with its last client */
  xterm = xvfb = 0;
  if (req_fd >= 0)
    close (req_fd);
  if (rep_fd >= 0)
    close (rep_fd);
  req_fd = rep_fd = -1;
  unlink (req_path);
  unlink (rep_path);
  unlink (auth_path);
  if (! trace)
    unlink (log_path);
  rmdir (workdir);
}

static int fail_start (const char * what, const char * bin) {
  if (! quiet)
    fprintf (stderr, "ref_xterm: %s '%s' (install xterm and xvfb, or 'make refs', "
                     "or set HEGEL_XTERM / HEGEL_XVFB)\n", what, bin);
  tear_down ();
  return -1;
}

int term_xterm_start (int required) {
  const char *  xvfb_bin = getenv ("HEGEL_XVFB");
  const char *  xterm_bin = getenv ("HEGEL_XTERM");
  const char *  feed_bin = getenv ("HEGEL_XTERM_FEED");
  const char *  argv[32];
  char          display[16], owner_pid[24];
  char **       env;
  struct pollfd p;
  term_screen   probe;
  ssize_t       got;
  int           argc, fds[2];

  if (owner != 0)
    return 0;
  if (xvfb_bin == NULL || *xvfb_bin == '\0')
    xvfb_bin = "Xvfb";
  if (xterm_bin == NULL || *xterm_bin == '\0')
    xterm_bin = "xterm";
  if (feed_bin == NULL || *feed_bin == '\0')
    feed_bin = TERM_XTERM_FEED;
  trace = getenv ("HEGEL_XTERM_TRACE") != NULL;
  quiet = ! required;
  if (access (feed_bin, X_OK) != 0) {
    if (! quiet)
      fprintf (stderr, "ref_xterm: helper %s is missing (make it, or set HEGEL_XTERM_FEED)\n", feed_bin);
    return -1;
  }

  snprintf (workdir, sizeof workdir, "/tmp/hegel-xterm-XXXXXX");
  if (mkdtemp (workdir) == NULL) {
    if (! quiet)
      perror ("ref_xterm: mkdtemp");
    return -1;
  }
  snprintf (req_path, sizeof req_path, "%s/request", workdir);
  snprintf (rep_path, sizeof rep_path, "%s/reply", workdir);
  snprintf (auth_path, sizeof auth_path, "%s/authority", workdir);
  snprintf (log_path, sizeof log_path, "%s/x.log", workdir);
  signal (SIGPIPE, SIG_IGN);            /* a dead helper is an error code, not a signal */
  if (write_authority () != 0 || mkfifo (req_path, 0600) != 0 || mkfifo (rep_path, 0600) != 0
      || pipe2 (fds, O_CLOEXEC) != 0)
    return fail_start ("cannot set up", workdir);
  /* Both ends ours: opening never blocks, and the helper never sees the
  ** end of the request stream because one case's process went away. */
  req_fd = open (req_path, O_RDWR | O_CLOEXEC);
  rep_fd = open (rep_path, O_RDWR | O_CLOEXEC);
  if (req_fd < 0 || rep_fd < 0)
    return fail_start ("cannot set up", workdir);

  /* The X server.  It writes its display number to descriptor 3 once it
  ** accepts connections. */
  argc = 0;
  argv[argc++] = xvfb_bin;
  argv[argc++] = "-displayfd";
  argv[argc++] = "3";
  argv[argc++] = "-screen";
  argv[argc++] = "0";
  argv[argc++] = "1280x1024x24";
  argv[argc++] = "-nolisten";
  argv[argc++] = "tcp";
  argv[argc++] = "-auth";
  argv[argc++] = auth_path;
  argv[argc++] = "-terminate";
  argv[argc] = NULL;
  xvfb = spawn (xvfb_bin, argv, environ, fds[1]);
  close (fds[1]);
  p.fd = fds[0];
  p.events = POLLIN;
  got = 0;
  if (xvfb > 0 && poll (&p, 1, START_TIMEOUT_MS) == 1)
    got = read (fds[0], display, sizeof display - 1);
  close (fds[0]);
  if (got <= 0)
    return fail_start ("cannot start an X server with", xvfb_bin);
  display[got] = '\0';
  display[strcspn (display, "\n")] = '\0';

  /* The terminal.  Compiled-in defaults only (-class), UTF-8 as mosh, no
  ** scrollbar, no utmp entry, and the window operations the helper needs:
  ** resizing and the checksum reports. */
  snprintf (owner_pid, sizeof owner_pid, "%ld", (long) getpid ());
  argc = 0;
  argv[argc++] = xterm_bin;
  argv[argc++] = "-class";
  argv[argc++] = "HegelXTerm";
  argv[argc++] = "-u8";
  argv[argc++] = "+sb";
  argv[argc++] = "-ut";
  argv[argc++] = "-geometry";
  argv[argc++] = "80x24+0+0";
  argv[argc++] = "-xrm";
  argv[argc++] = "*allowWindowOps: true";
  argv[argc++] = "-xrm";
  argv[argc++] = "*decTerminalID: 420";
  argv[argc++] = "-e";
  argv[argc++] = feed_bin;
  argv[argc++] = req_path;
  argv[argc++] = rep_path;
  argv[argc++] = owner_pid;
  argv[argc] = NULL;
  env = make_env (display);
  xterm = env == NULL ? 0 : spawn (xterm_bin, argv, env, -1);
  free (env);
  if (xterm <= 0)
    return fail_start ("cannot start", xterm_bin);

  owner = getpid ();
  if (term_xterm_run ((const unsigned char *) "", 0, 2, 2, &probe) != 0) {
    owner = 0;
    return fail_start ("no answer from", xterm_bin);
  }
  atexit (term_xterm_stop);
  return 0;
}

void term_xterm_stop (void) {
  if (owner == 0 || getpid () != owner)     /* a forked test case: not ours to stop */
    return;
  tear_down ();
  owner = 0;
}

int term_xterm_ready (void) {
  return owner != 0;
}

/* ---- one case ------------------------------------------------------------ */

/* The next line of the reply fifo, without its newline.  NULL on timeout. */
static char * read_line (char * line, size_t cap, int timeout_ms) {
  for (;;) {
    char *        nl = memchr (rbuf, '\n', rlen);
    struct pollfd p = { .fd = rep_fd, .events = POLLIN };
    ssize_t       got;

    if (nl != NULL) {
      size_t len = (size_t) (nl - rbuf);
      size_t keep = len < cap - 1 ? len : cap - 1;
      memcpy (line, rbuf, keep);
      line[keep] = '\0';
      if (trace)
        fprintf (stderr, "xterm < %s\n", line);
      rlen -= len + 1;
      memmove (rbuf, nl + 1, rlen);
      return line;
    }
    if (rlen == sizeof rbuf)            /* an over-long line: drop what we have of it */
      rlen = 0;
    if (poll (&p, 1, timeout_ms) != 1)
      return NULL;
    got = read (rep_fd, rbuf + rlen, sizeof rbuf - rlen);
    if (got <= 0)
      return NULL;
    rlen += (size_t) got;
  }
}

int term_xterm_run (const unsigned char * bytes, size_t n,
                    int rows, int cols, term_screen * out)
{
  static unsigned serial;
  char            tag[48], line[TERM_MAX_COLS + 128], request[4096];
  size_t          hlen, tlen;
  int             timeout = answered ? REPLY_TIMEOUT_MS : START_TIMEOUT_MS;

  if (owner == 0 || rows < 1 || rows > TERM_MAX_ROWS || cols < 1 || cols > TERM_MAX_COLS)
    return -1;
  if (rbuf_pid != getpid ()) {
    rbuf_pid = getpid ();
    rlen = 0;
  }
  tlen = (size_t) snprintf (tag, sizeof tag, "c%ld-%u", (long) getpid (), serial++);
  hlen = (size_t) snprintf (request, sizeof request, "%s %d %d %zu\n", tag, rows, cols, n);
  if (trace) {
    fprintf (stderr, "xterm > %.*s  ", (int) hlen - 1, request);
    for (size_t i = 0; i < n; i++)
      if (bytes[i] > 0x20 && bytes[i] < 0x7f && bytes[i] != '\\')
        fputc (bytes[i], stderr);
      else
        fprintf (stderr, "\\%03o", bytes[i]);
    fputc ('\n', stderr);
  }
  /* One write when it fits a pipe's atomic size, so a case killed half-way
  ** leaves either a whole request or none. */
  if (hlen + n <= sizeof request) {
    memcpy (request + hlen, bytes, n);
    if (write (req_fd, request, hlen + n) != (ssize_t) (hlen + n))
      return -1;
  } else {
    if (write (req_fd, request, hlen) != (ssize_t) hlen)
      return -1;
    for (size_t done = 0; done < n;) {
      ssize_t w = write (req_fd, bytes + done, n - done);
      if (w <= 0)
        return -1;
      done += (size_t) w;
    }
  }

  /* Our answer is the one with our tag: anything before it was meant for a
  ** case that did not wait for it. */
  for (;;) {
    if (read_line (line, sizeof line, timeout) == NULL)
      return -1;
    if (strncmp (line, tag, tlen) == 0 && line[tlen] == ' ')
      break;
  }
  if (sscanf (line + tlen, " ok %d %d %d", &out->cur_row, &out->cur_col, &out->pending_wrap) != 3) {
    if (! trace && ! quiet)
      fprintf (stderr, "ref_xterm: %s\n", line + tlen + 1);
    return -1;
  }
  out->rows = rows;
  out->cols = cols;
  for (int r = 0; r < rows; r++) {
    if (read_line (line, sizeof line, timeout) == NULL || (int) strlen (line) != cols)
      return -1;
    memcpy (out->cell[r], line, (size_t) cols + 1);
  }
  answered = 1;
  return 0;
}
