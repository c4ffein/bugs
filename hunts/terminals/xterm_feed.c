/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein */

/* The program ref_xterm.c runs inside xterm, in place of a shell.
**
**   xterm_feed <request fifo> <reply fifo> <owner pid>
**
** xterm has no control mode and no way to dump its screen to a file, but it
** answers questions on its own pty, and this program is the one holding
** that pty.  So it serves requests, one test case each:
**
**   request   "<tag> <rows> <cols> <n>\n" then n bytes
**   reply     "<tag> ok <cursor row> <cursor col> <pending wrap>\n" then
**             rows lines of cols characters; or "<tag> err <why>\n"
**
** For a case it resizes the window (CSI 8 ; rows ; cols t) and waits for
** the pty to have the new size, resets the terminal (RIS), writes the
** bytes, then asks:
**   - where the cursor is (CSI 6 n), and whether it waits to wrap (DECCIR,
**     CSI 1 $ w: bit 4 of its flags field; -1 when xterm does not say);
**   - what is in every cell: the checksum of the one-cell rectangle
**     (DECRQCRA), with the checksum extension that makes it the character
**     itself (XTCHECKSUM 23: not negated, no attributes, blanks counted,
**     and the cell as displayed.  Without that last bit xterm 398 sums the
**     characters "as received", a side array that insert and delete
**     character do not shift: the report then disagrees with the window).
** A device status request (CSI 5 n) after each batch of questions marks its
** end: its answer comes only once xterm has parsed everything before it.
**
** The window keeps its xterm from one case to the next: RIS is what stands
** between them.  It exits when the owner does, and xterm with it. */

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define MAX_ROWS   24
#define MAX_COLS   132
#define ANSWER_MS  3000

static pid_t owner;

static int write_all (int fd, const char * p, size_t n) {
  while (n > 0) {
    ssize_t w = write (fd, p, n);
    if (w < 0 && errno == EINTR)
      continue;
    if (w <= 0)
      return -1;
    p += w;
    n -= (size_t) w;
  }
  return 0;
}

static long now_ms (void) {
  struct timespec t;
  clock_gettime (CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000L + t.tv_nsec / 1000000L;
}

/* ---- one buffered reader per descriptor ---------------------------------- */

typedef struct reader {
  int    fd;
  size_t len, pos;
  char   buf[4096];
} reader;

/* The next byte, -1 after timeout_ms without one (or at end of file). */
static int next_byte (reader * r, int timeout_ms) {
  if (r->pos == r->len) {
    struct pollfd p = { .fd = r->fd, .events = POLLIN };
    ssize_t       got;

    if (poll (&p, 1, timeout_ms) != 1)
      return -1;
    got = read (r->fd, r->buf, sizeof r->buf);
    if (got <= 0)
      return -1;
    r->len = (size_t) got;
    r->pos = 0;
  }
  return (unsigned char) r->buf[r->pos++];
}

/* ---- the terminal's answers ---------------------------------------------- */

static reader tty = { .fd = 0 };

/* The next control sequence xterm sent, without its ESC: "[...<final>" for
** a CSI, "P...<ESC>\" for a DCS (the terminator dropped).  0, or -1 when
** nothing more comes. */
static int next_answer (char * seq, size_t cap) {
  long   deadline = now_ms () + ANSWER_MS;
  size_t len = 0;
  int    c;

  do {
    c = next_byte (&tty, (int) (deadline - now_ms ()));
    if (c < 0 || now_ms () > deadline)
      return -1;
  } while (c != 0x1b);
  c = next_byte (&tty, ANSWER_MS);
  if (c < 0)
    return -1;
  seq[len++] = (char) c;
  if (c == '[') {
    do {
      c = next_byte (&tty, ANSWER_MS);
      if (c < 0)
        return -1;
      if (len + 1 < cap)
        seq[len++] = (char) c;
    } while (c < 0x40 || c > 0x7e);
  } else if (c == 'P') {
    int prev = 0;
    for (;;) {
      c = next_byte (&tty, ANSWER_MS);
      if (c < 0)
        return -1;
      if (prev == 0x1b && c == '\\') {
        len--;                          /* the ESC of the terminator */
        break;
      }
      if (len + 1 < cap)
        seq[len++] = (char) c;
      prev = c;
    }
  }
  seq[len] = '\0';
  return 0;
}

/* ---- one case ------------------------------------------------------------ */

static int cur_rows = -1, cur_cols = -1;

static int resize (int rows, int cols) {
  struct winsize ws;
  char           seq[32];
  long           deadline = now_ms () + ANSWER_MS;

  if (rows == cur_rows && cols == cur_cols)
    return 0;
  cur_rows = cur_cols = -1;
  snprintf (seq, sizeof seq, "\033[8;%d;%dt", rows, cols);
  if (write_all (1, seq, strlen (seq)) != 0)
    return -1;
  /* The X server grants the size, xterm hears of it, resizes its screen and
  ** then the pty: the last step is the one we can see. */
  for (;;) {
    if (ioctl (0, TIOCGWINSZ, &ws) == 0 && ws.ws_row == rows && ws.ws_col == cols)
      break;
    if (now_ms () > deadline)
      return -1;
    usleep (200);
  }
  cur_rows = rows;
  cur_cols = cols;
  return 0;
}

static const char * run_case (const char * bytes, size_t n, int rows, int cols,
                              int * cur_row, int * cur_col, int * pending,
                              char cell[MAX_ROWS][MAX_COLS + 1])
{
  char seq[128], ask[MAX_COLS * 40 + 16];
  int  row = -1, col = -1;

  if (resize (rows, cols) != 0)
    return "xterm did not take the size";
  if (write_all (1, "\033c\033[23#y", 8) != 0 || write_all (1, bytes, n) != 0)
    return "write to xterm";

  *pending = -1;
  if (write_all (1, "\033[6n\033[1$w\033[5n", 13) != 0)
    return "write to xterm";
  for (;;) {
    int a, b, c;
    char flags;

    if (next_answer (seq, sizeof seq) != 0)
      return "no cursor report";
    if (strcmp (seq, "[0n") == 0)
      break;
    if (row < 0 && sscanf (seq, "[%d;%d%c", &a, &b, &flags) == 3 && flags == 'R') {
      row = a;
      col = b;
    } else if (sscanf (seq, "P1$u%d;%d;%d;%*[^;];%*[^;];%c", &a, &b, &c, &flags) == 4)
      *pending = (flags & 8) != 0;
  }
  if (row < 1 || row > rows || col < 1 || col > cols)
    return "cursor report out of the screen";
  *cur_row = row - 1;
  *cur_col = col - 1;

  for (int r = 0; r < rows; r++) {
    size_t len = 0;
    int    seen = 0;

    for (int c = 0; c < cols; c++)
      len += (size_t) sprintf (ask + len, "\033[%d;1;%d;%d;%d;%d*y", c + 1, r + 1, c + 1, r + 1, c + 1);
    len += (size_t) sprintf (ask + len, "\033[5n");
    if (write_all (1, ask, len) != 0)
      return "write to xterm";
    memset (cell[r], 0, MAX_COLS + 1);
    for (;;) {
      unsigned sum;
      int      id;

      if (next_answer (seq, sizeof seq) != 0)
        return "no checksum report (allowWindowOps off, or not a VT420?)";
      if (strcmp (seq, "[0n") == 0)
        break;
      if (sscanf (seq, "P%d!~%x", &id, &sum) == 2 && id >= 1 && id <= cols) {
        cell[r][id - 1] = sum == 0 ? ' ' : sum >= 0x20 && sum <= 0x7e ? (char) sum : '?';
        seen++;
      }
    }
    if (seen != cols)
      return "checksum reports missing";
  }
  return NULL;
}

/* ---- requests ------------------------------------------------------------ */

static reader req;

/* The next request byte.  Waits for as long as the owner lives. */
static int request_byte (void) {
  for (;;) {
    int c = next_byte (&req, 1000);
    if (c >= 0)
      return c;
    if (kill (owner, 0) != 0)
      _exit (0);
  }
}

int main (int argc, char ** argv) {
  struct termios tio;
  static char    bytes[65536], cell[MAX_ROWS][MAX_COLS + 1];
  static char    reply[MAX_ROWS * (MAX_COLS + 1) + 256];
  int            rep;

  if (argc != 4) {
    fprintf (stderr, "usage: xterm_feed <request fifo> <reply fifo> <owner pid>\n");
    return 2;
  }
  owner = (pid_t) atol (argv[3]);
  signal (SIGWINCH, SIG_IGN);
  signal (SIGPIPE, SIG_IGN);

  /* Raw: bytes reach xterm as written, its answers are not echoed back. */
  if (tcgetattr (0, &tio) == 0) {
    cfmakeraw (&tio);
    tcsetattr (0, TCSANOW, &tio);
  }
  req.fd = open (argv[1], O_RDONLY);
  rep = open (argv[2], O_WRONLY);
  if (req.fd < 0 || rep < 0)
    return 1;

  for (;;) {
    char         header[128], tag[64];
    const char * why;
    size_t       len = 0, n = 0;
    int          rows, cols, c, cur_row = 0, cur_col = 0, pending = -1;

    while ((c = request_byte ()) != '\n')
      if (len + 1 < sizeof header)
        header[len++] = (char) c;
    header[len] = '\0';
    if (sscanf (header, "%63s %d %d %zu", tag, &rows, &cols, &n) != 4 || n > sizeof bytes)
      return 1;                         /* out of step with the owner: give up */
    for (size_t i = 0; i < n; i++)
      bytes[i] = (char) request_byte ();

    if (rows < 1 || rows > MAX_ROWS || cols < 1 || cols > MAX_COLS)
      why = "size out of range";
    else
      why = run_case (bytes, n, rows, cols, &cur_row, &cur_col, &pending, cell);

    if (why != NULL)
      len = (size_t) snprintf (reply, sizeof reply, "%s err %s\n", tag, why);
    else {
      len = (size_t) snprintf (reply, sizeof reply, "%s ok %d %d %d\n", tag, cur_row, cur_col, pending);
      for (int r = 0; r < rows; r++)
        len += (size_t) sprintf (reply + len, "%.*s\n", cols, cell[r]);
    }
    if (write_all (rep, reply, len) != 0)
      return 1;
  }
}
