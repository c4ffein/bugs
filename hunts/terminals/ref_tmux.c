/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein */

/* tmux, driven the way mosh's own test suite uses it (run the bytes in a
** pane, capture the screen).
**
** One private server per test binary (its socket and the case files live in
** a mkdtemp directory, no config file) and one control-mode client
** (`tmux -C`), kept open: commands go down its stdin, answers come back
** between %begin and %end lines, so a case costs no tmux process.  Each case
** gets a fresh detached session, sized rows x cols, running tmux_feed (see
** tmux_feed.c for why a helper program and not `cat`).  About 2 ms a case.
**
** Fork mode: test cases run in forked children, one at a time, and use the
** client's pipes they inherited; the parent only starts and stops it.
**
** Environment: HEGEL_TMUX (the tmux binary, default "tmux"),
** HEGEL_TMUX_FEED (the helper, default: the path compiled in),
** HEGEL_TMUX_TRACE (set: every line to and from tmux goes to stderr). */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "term.h"

#ifndef TERM_TMUX_FEED
#define TERM_TMUX_FEED "tmux_feed"
#endif

#define REPLY_TIMEOUT_MS 5000

extern char ** environ;

static const char * tmux_bin;
static const char * feed_bin;
static char         workdir[64];
static char         sock[80];
static pid_t        owner, client;
static int          to_tmux = -1, from_tmux = -1, trace, quiet;

/* Unread bytes of the client's output.  Per process: a forked case starts
** with whatever its parent had, which is stale by then (see fresh_reader). */
static char   rbuf[8192];
static size_t rlen;
static pid_t  rbuf_pid;

/* The environment tmux runs in: ours without TMUX (we may be inside one). */
static char ** make_env (void) {
  size_t  n = 0, k = 0;
  char ** e;

  while (environ[n] != NULL)
    n++;
  e = malloc ((n + 2) * sizeof *e);
  if (e == NULL)
    return environ;
  for (size_t i = 0; i < n; i++)
    if (strncmp (environ[i], "TMUX=", 5) != 0 && strncmp (environ[i], "TERM=", 5) != 0)
      e[k++] = environ[i];
  e[k++] = "TERM=xterm-256color";
  e[k] = NULL;
  return e;
}

/* Forget what another process read, and what is left in the pipe from a
** case that was killed mid-answer. */
static void fresh_reader (void) {
  char   junk[4096];
  struct pollfd p = { .fd = from_tmux, .events = POLLIN };

  if (rbuf_pid == getpid ())
    return;
  rbuf_pid = getpid ();
  rlen = 0;
  while (poll (&p, 1, 0) == 1 && read (from_tmux, junk, sizeof junk) > 0)
    ;
}

/* The next line of the client's output, without its newline.  NULL on
** timeout or when the client is gone. */
static char * read_line (char * line, size_t cap) {
  for (;;) {
    char *        nl = memchr (rbuf, '\n', rlen);
    struct pollfd p = { .fd = from_tmux, .events = POLLIN };
    ssize_t       got;

    if (nl != NULL) {
      size_t len = (size_t) (nl - rbuf);
      size_t keep = len < cap - 1 ? len : cap - 1;
      memcpy (line, rbuf, keep);
      line[keep] = '\0';
      if (trace)
        fprintf (stderr, "tmux < %s\n", line);
      rlen -= len + 1;
      memmove (rbuf, nl + 1, rlen);
      return line;
    }
    if (rlen == sizeof rbuf)            /* an over-long line: drop what we have of it */
      rlen = 0;
    if (poll (&p, 1, REPLY_TIMEOUT_MS) != 1)
      return NULL;
    got = read (from_tmux, rbuf + rlen, sizeof rbuf - rlen);
    if (got <= 0)
      return NULL;
    rlen += (size_t) got;
  }
}

/* Read one answer: the lines between %begin and %end (0) or %error (1).
** Notifications outside a block (%sessions-changed, ...) are skipped.  The
** lines go to out, newline-terminated; -1 when the client did not answer. */
static int read_reply (char * out, size_t cap) {
  char   line[4 * TERM_MAX_COLS + 64];
  size_t len = 0;
  int    inside = 0;

  if (out != NULL && cap > 0)
    out[0] = '\0';
  while (read_line (line, sizeof line) != NULL) {
    if (! inside) {
      inside = strncmp (line, "%begin ", 7) == 0;
      continue;
    }
    if (strncmp (line, "%end ", 5) == 0)
      return 0;
    if (strncmp (line, "%error ", 7) == 0)
      return 1;
    if (out != NULL && len + strlen (line) + 2 <= cap) {
      len += (size_t) sprintf (out + len, "%s\n", line);
    }
  }
  return -1;
}

static int send_command (const char * command) {
  size_t n = strlen (command);

  if (trace)
    fprintf (stderr, "tmux > %s\n", command);
  return write (to_tmux, command, n) == (ssize_t) n && write (to_tmux, "\n", 1) == 1 ? 0 : -1;
}

/* One command, one answer. */
static int tmux (const char * command, char * out, size_t cap) {
  fresh_reader ();
  if (send_command (command) != 0)
    return -1;
  return read_reply (out, cap);
}

int term_tmux_start (int required) {
  char                       keep_pid[24];
  const char *               argv[20];
  int                        argc = 0, down[2], up[2];
  posix_spawn_file_actions_t fa;

  if (owner != 0)
    return 0;
  quiet = ! required;
  tmux_bin = getenv ("HEGEL_TMUX");
  if (tmux_bin == NULL || *tmux_bin == '\0')
    tmux_bin = "tmux";
  trace = getenv ("HEGEL_TMUX_TRACE") != NULL;
  feed_bin = getenv ("HEGEL_TMUX_FEED");
  if (feed_bin == NULL || *feed_bin == '\0')
    feed_bin = TERM_TMUX_FEED;
  if (access (feed_bin, X_OK) != 0) {
    if (! quiet)
      fprintf (stderr, "ref_tmux: helper %s is missing (make it, or set HEGEL_TMUX_FEED)\n", feed_bin);
    return -1;
  }
  snprintf (workdir, sizeof workdir, "/tmp/hegel-mosh-XXXXXX");
  if (mkdtemp (workdir) == NULL) {
    if (! quiet)
      perror ("ref_tmux: mkdtemp");
    return -1;
  }
  snprintf (sock, sizeof sock, "%s/tmux.sock", workdir);
  snprintf (keep_pid, sizeof keep_pid, "%ld", (long) getpid ());

  /* The client's own session only keeps the server up: its program lives
  ** as long as we do, so a killed test does not leave a server behind. */
  argv[argc++] = tmux_bin;
  argv[argc++] = "-S";
  argv[argc++] = sock;
  argv[argc++] = "-f";
  argv[argc++] = "/dev/null";
  argv[argc++] = "-C";
  argv[argc++] = "new-session";
  argv[argc++] = "-s";
  argv[argc++] = "keep";
  argv[argc++] = "-x";
  argv[argc++] = "80";
  argv[argc++] = "-y";
  argv[argc++] = "24";
  argv[argc++] = feed_bin;
  argv[argc++] = "--keep";
  argv[argc++] = keep_pid;
  argv[argc] = NULL;

  if (pipe2 (down, O_CLOEXEC) != 0 || pipe2 (up, O_CLOEXEC) != 0) {
    rmdir (workdir);
    return -1;
  }
  posix_spawn_file_actions_init (&fa);
  posix_spawn_file_actions_adddup2 (&fa, down[0], 0);
  posix_spawn_file_actions_adddup2 (&fa, up[1], 1);
  if (posix_spawnp (&client, tmux_bin, &fa, NULL, (char * const *) argv, make_env ()) != 0)
    client = 0;
  posix_spawn_file_actions_destroy (&fa);
  close (down[0]);
  close (up[1]);
  to_tmux = down[1];
  from_tmux = up[0];
  signal (SIGPIPE, SIG_IGN);            /* a dead client is an error code, not a signal */

  /* The first answer is new-session's own. */
  if (client == 0 || read_reply (NULL, 0) != 0
      || tmux ("set -g status off", NULL, 0) != 0 || tmux ("set -g history-limit 0", NULL, 0) != 0) {
    if (! quiet)
      fprintf (stderr, "ref_tmux: cannot start a tmux server with '%s' "
                       "(install tmux, or 'make refs', or set HEGEL_TMUX)\n", tmux_bin);
    if (client != 0) {
      kill (client, SIGKILL);
      waitpid (client, NULL, 0);
    }
    unlink (sock);
    rmdir (workdir);
    return -1;
  }
  owner = getpid ();
  atexit (term_tmux_stop);
  return 0;
}

void term_tmux_stop (void) {
  if (owner == 0 || getpid () != owner)     /* a forked test case: not ours to stop */
    return;
  send_command ("kill-server");
  close (to_tmux);
  close (from_tmux);
  /* The client normally follows its server; do not hang on it if not. */
  for (int i = 0; i < 100 && waitpid (client, NULL, WNOHANG) == 0; i++)
    usleep (10000);
  if (kill (client, SIGKILL) == 0)
    waitpid (client, NULL, 0);
  unlink (sock);
  rmdir (workdir);                          /* cases remove their own files */
  owner = 0;
}

int term_tmux_ready (void) {
  return owner != 0;
}

/* Wait for tmux_feed's byte: tmux has interpreted the whole input. */
static int wait_fed (const char * fifo) {
  struct pollfd p;
  char          c = 0;
  int           ok;

  p.fd = open (fifo, O_RDONLY | O_NONBLOCK);
  if (p.fd < 0)
    return -1;
  p.events = POLLIN;
  ok = poll (&p, 1, REPLY_TIMEOUT_MS) == 1 && read (p.fd, &c, 1) == 1 && c == 'k';
  close (p.fd);
  return ok ? 0 : -1;
}

int term_tmux_run (const unsigned char * bytes, size_t n,
                   int rows, int cols, term_screen * out)
{
  static unsigned serial;
  char            name[48], file[128], fifo[128], command[1024];
  char            where[64], dump[TERM_MAX_ROWS * (4 * TERM_MAX_COLS + 1) + 64];
  int             fd, cx, cy, pw, ph, rc = -1;
  const char *    p;

  if (owner == 0 || rows < 1 || rows > TERM_MAX_ROWS || cols < 1 || cols > TERM_MAX_COLS)
    return -1;
  snprintf (name, sizeof name, "c%ld-%u", (long) getpid (), serial++);
  snprintf (file, sizeof file, "%s/%s.bin", workdir, name);
  snprintf (fifo, sizeof fifo, "%s/%s.fifo", workdir, name);

  fd = open (file, O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (fd < 0)
    return -1;
  if (write (fd, bytes, n) != (ssize_t) n || close (fd) != 0 || mkfifo (fifo, 0600) != 0) {
    unlink (file);
    return -1;
  }

  /* Several words after the options: tmux runs the helper itself, no shell. */
  snprintf (command, sizeof command, "new-session -d -s %s -x %d -y %d '%s' '%s' '%s'",
            name, cols, rows, feed_bin, file, fifo);
  if (tmux (command, NULL, 0) == 0) {
    if (wait_fed (fifo) == 0) {
      snprintf (command, sizeof command, "display-message -p -t =%s: "
                "'#{cursor_x} #{cursor_y} #{pane_width} #{pane_height}'", name);
      if (tmux (command, where, sizeof where) == 0) {
        snprintf (command, sizeof command, "capture-pane -p -t =%s:", name);
        rc = tmux (command, dump, sizeof dump);
      }
    }
    snprintf (command, sizeof command, "kill-session -t =%s", name);
    tmux (command, NULL, 0);
  }
  unlink (file);
  unlink (fifo);
  if (rc != 0)
    return -1;

  if (sscanf (where, "%d %d %d %d", &cx, &cy, &pw, &ph) != 4 || pw != cols || ph != rows)
    return -1;
  out->rows = rows;
  out->cols = cols;
  out->cur_row = cy;
  out->pending_wrap = cx >= cols;         /* tmux parks the cursor past the last column */
  out->cur_col = cx >= cols ? cols - 1 : cx;

  /* capture-pane prints one line per row, trailing blanks dropped. */
  p = dump;
  for (int r = 0; r < rows; r++) {
    int c = 0;
    while (*p != '\0' && *p != '\n') {
      unsigned char b = (unsigned char) *p++;
      if ((b & 0xc0) == 0x80)             /* continuation byte of a UTF-8 character */
        continue;
      if (c < cols)
        out->cell[r][c++] = b >= 0x20 && b <= 0x7e ? (char) b : '?';
    }
    if (*p == '\n')
      p++;
    while (c < cols)
      out->cell[r][c++] = ' ';
    out->cell[r][cols] = '\0';
  }
  return 0;
}
