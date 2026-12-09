/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein */

/* screens <columns> <rows> '<printf argument>'
**
** What mosh and every reference show for one byte stream, printed as the
** [[comparison]] table of a bug record (PLAN.md, 3.3): the evidence of a
** difference, to be read and then pasted, never written by hand.  The stream
** is given as the hunt's reports print it, the argument of a shell printf
** (\033, \e, \n, \xHH, %%).
**
** `make screens` runs it, names each program with its version and says how
** it was run; without SCREENS_<NAME> in the environment a program is named
** by its backend, and without SCREENS_BY the run by this program. */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "term.h"

typedef struct backend {
  const char * name;
  const char * env;                     /* SCREENS_<NAME>: its label */
  term_run_fn  run;
  int       (* ready) (void);           /* NULL: nothing to start */
} backend;

static const backend backends[] = {
  { "mosh", "SCREENS_MOSH", term_mosh_run, NULL },
  { "xterm", "SCREENS_XTERM", term_xterm_run, term_xterm_ready },
  { "tmux", "SCREENS_TMUX", term_tmux_run, term_tmux_ready },
#ifdef TERM_HAVE_VTERM
  { "libvterm", "SCREENS_VTERM", term_vterm_run, NULL },
#endif
#ifdef TERM_HAVE_ALACRITTY
  { "alacritty", "SCREENS_ALACRITTY", term_alacritty_run, NULL },
#endif
#ifdef TERM_HAVE_GHOSTTY
  { "ghostty", "SCREENS_GHOSTTY", term_ghostty_run, NULL },
#endif
  { NULL, NULL, NULL, NULL }
};

/* The bytes a shell printf would write for this argument.  Returns their
** number, or -1 on an escape it does not know (better than guessing). */
static long decode (const char * s, unsigned char * out, size_t max) {
  size_t n = 0;

  while (*s != '\0') {
    unsigned int b = (unsigned char) *s++;

    if (b == '%') {
      if (*s++ != '%')
        return -1;
    }
    else if (b == '\\') {
      int c = *s++;

      if (c >= '0' && c <= '7') {
        int digits = 1;

        b = (unsigned int) (c - '0');
        while (digits < 3 && *s >= '0' && *s <= '7') {
          b = b * 8 + (unsigned int) (*s++ - '0');
          digits++;
        }
      }
      else if (c == 'x' && isxdigit ((unsigned char) s[0]) && isxdigit ((unsigned char) s[1])) {
        char hex[3] = { s[0], s[1], '\0' };

        b = (unsigned int) strtoul (hex, NULL, 16);
        s += 2;
      }
      else if (c == 'e') b = 27;
      else if (c == 'n') b = '\n';
      else if (c == 'r') b = '\r';
      else if (c == 't') b = '\t';
      else if (c == 'b') b = '\b';
      else if (c == 'a') b = 7;
      else if (c == '\\') b = '\\';
      else
        return -1;
    }
    if (n >= max || b > 255)
      return -1;
    out[n++] = (unsigned char) b;
  }
  return (long) n;
}

/* A TOML basic string. */
static void put_string (const char * s) {
  putchar ('"');
  for (; *s != '\0'; s++) {
    if (*s == '"' || *s == '\\')
      putchar ('\\');
    putchar (*s);
  }
  putchar ('"');
}

int main (int argc, char ** argv) {
  static unsigned char bytes[4096];
  const backend * b;
  const char *    by = getenv ("SCREENS_BY");
  char            date[16];
  time_t          now = time (NULL);
  long            n;
  int             cols, rows, missing = 0;

  if (argc != 4 || (cols = atoi (argv[1])) < 1 || cols > TERM_MAX_COLS ||
      (rows = atoi (argv[2])) < 1 || rows > TERM_MAX_ROWS) {
    fprintf (stderr, "usage: screens <columns, 1..%d> <rows, 1..%d> '<printf argument>'\n", TERM_MAX_COLS, TERM_MAX_ROWS);
    return 2;
  }
  if ((n = decode (argv[3], bytes, sizeof bytes)) < 0) {
    fprintf (stderr, "screens: an escape that is not \\NNN, \\xHH, \\e, \\n, \\r, \\t, \\b, \\a, \\\\ or %%%%\n");
    return 2;
  }
  term_tmux_start (0);
  term_xterm_start (0);
  strftime (date, sizeof date, "%Y-%m-%d", gmtime (&now));

  printf ("[[comparison]]\ninput   = ");
  {
    char   line[sizeof bytes + 16];

    snprintf (line, sizeof line, "printf '%s'", argv[3]);
    put_string (line);
  }
  printf ("\ncolumns = %d\nrows    = %d\ndate    = \"%s\"\nby      = ", cols, rows, date);
  put_string (by != NULL && by[0] != '\0' ? by : "hunts/terminals/screens.c");
  putchar ('\n');

  for (b = backends; b->name != NULL; b++) {
    const char * label = getenv (b->env);
    term_screen  s;
    int          r;

    if (label == NULL || label[0] == '\0')
      label = b->name;
    if ((b->ready != NULL && !b->ready ()) || b->run (bytes, (size_t) n, rows, cols, &s) != 0) {
      fprintf (stderr, "screens: %s did not answer, left out\n", b->name);
      missing++;
      continue;
    }
    printf ("\n[[comparison.shows]]\nprogram = ");
    put_string (label);
    printf ("\nscreen  = [");
    for (r = 0; r < s.rows; r++) {
      if (r > 0)
        printf (", ");
      put_string (s.cell[r]);
    }
    printf ("]\ncursor  = [%d, %d]\n", s.cur_row, s.cur_col);
    if (s.pending_wrap >= 0)
      printf ("pending_wrap = %s\n", s.pending_wrap ? "true" : "false");
  }
  term_tmux_stop ();
  term_xterm_stop ();
  return missing ? 1 : 0;
}
