/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein */

/* The program ref_tmux.c runs inside a tmux pane.
**
**   tmux_feed <file> <fifo>     write <file> to the pane, raw, then wait
**                               until tmux has interpreted all of it
**   tmux_feed --keep <pid>      stay alive while process <pid> does (keeps
**                               the tmux server up between cases, and lets
**                               it exit if the test is killed)
**
** "Has interpreted all of it" cannot be read from outside: a pane whose
** program exits is torn down with whatever the server had not read yet.  So
** the program asks the terminal a question after its last byte (cursor
** position report, CSI 6 n) and waits for the answer on its input, which
** tmux sends only once it has parsed everything before the question.  Then
** it writes one byte to <fifo> and sleeps until the session is killed. */

#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

static int write_all (int fd, const char * p, size_t n) {
  while (n > 0) {
    ssize_t w = write (fd, p, n);
    if (w <= 0)
      return -1;
    p += w;
    n -= (size_t) w;
  }
  return 0;
}

int main (int argc, char ** argv) {
  struct termios tio;
  char           buf[4096];
  ssize_t        got;
  int            in, fifo;
  char           c, verdict = 'k';

  if (argc == 3 && strcmp (argv[1], "--keep") == 0) {
    pid_t parent = (pid_t) atol (argv[2]);
    while (kill (parent, 0) == 0)
      sleep (1);
    return 0;
  }
  if (argc != 3) {
    fprintf (stderr, "usage: tmux_feed <file> <fifo> | tmux_feed --keep <pid>\n");
    return 2;
  }

  /* Raw: bytes reach tmux as written (no \n -> \r\n), and the answer to
  ** the question is not echoed onto the screen. */
  if (tcgetattr (0, &tio) == 0) {
    cfmakeraw (&tio);
    tcsetattr (0, TCSANOW, &tio);
  }

  in = open (argv[1], O_RDONLY);
  if (in < 0)
    verdict = 'e';
  else {
    while ((got = read (in, buf, sizeof buf)) > 0)
      if (write_all (1, buf, (size_t) got) != 0)
        verdict = 'e';
    close (in);
  }

  if (write_all (1, "\033[6n", 4) != 0)
    verdict = 'e';
  while (verdict == 'k') {              /* the answer ends with 'R' */
    if (read (0, &c, 1) != 1)
      verdict = 'e';
    else if (c == 'R')
      break;
  }

  fifo = open (argv[2], O_WRONLY);
  if (fifo >= 0) {
    (void) ! write (fifo, &verdict, 1);
    close (fifo);
  }
  for (;;)
    pause ();
}
