/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein */

/* One screen model for every terminal emulator this target compares.
**
** A backend takes the bytes a program wrote to the terminal, feeds them to
** a fresh rows x cols emulator and returns what a user would see: the text
** of each row and where the cursor is.  Colours and other attributes are
** not part of the model.
**
** Backends:
**   mosh       the code under test (mosh_adapter.cc, mosh's own parser and
**              emulator, from a pinned checkout)
**   xterm      the real xterm on a display without a screen (ref_xterm.c);
**              the terminal mosh models itself on
**   tmux       as in mosh's own test suite (ref_tmux.c)
**   vterm, alacritty, ghostty
**              libraries, in process
**
** One of xterm and tmux is a test's oracle: the property passes or fails
** against it (term_check.h).  Every other backend is advisory: reported
** next to a failure, to tell "mosh is alone" from "the oracle is the odd
** one out"; never decides a verdict. */

#ifndef HEGEL_IRL_MOSH_TERM_H
#define HEGEL_IRL_MOSH_TERM_H

#include <stddef.h>

#define TERM_MAX_ROWS 24
#define TERM_MAX_COLS 132

typedef struct term_screen {
  int  rows, cols;
  /* 0-based.  A cursor waiting to wrap after the last column is reported
  ** on the last column (cur_col == cols - 1): emulators differ in how they
  ** store that state, not in what they show. */
  int  cur_row, cur_col;
  /* 1 / 0 when the backend can tell whether the next printed character
  ** will wrap first, -1 when it cannot.  Informative: never compared. */
  int  pending_wrap;
  /* One byte per cell, rows NUL-terminated at cols: the cell's character
  ** when it is printable ASCII, ' ' for an empty cell, '?' for anything
  ** else (the generators only print ASCII). */
  char cell[TERM_MAX_ROWS][TERM_MAX_COLS + 1];
} term_screen;

/* Feed bytes[0..n) to a fresh rows x cols terminal and fill *out.
** rows <= TERM_MAX_ROWS, cols <= TERM_MAX_COLS.  Returns 0, or -1 when the
** backend could not run (out is then unspecified). */
typedef int (*term_run_fn) (const unsigned char * bytes, size_t n,
                            int rows, int cols, term_screen * out);

#ifdef __cplusplus
extern "C" {
#endif

int term_mosh_run      (const unsigned char * bytes, size_t n,
                        int rows, int cols, term_screen * out);
int term_tmux_run      (const unsigned char * bytes, size_t n,
                        int rows, int cols, term_screen * out);
int term_xterm_run     (const unsigned char * bytes, size_t n,
                        int rows, int cols, term_screen * out);
int term_vterm_run     (const unsigned char * bytes, size_t n,
                        int rows, int cols, term_screen * out);
int term_alacritty_run (const unsigned char * bytes, size_t n,
                        int rows, int cols, term_screen * out);
int term_ghostty_run   (const unsigned char * bytes, size_t n,
                        int rows, int cols, term_screen * out);

/* tmux runs as one server per test binary: start it before the first run
** (-1 when tmux is missing; with a message on stderr if `required`), stop
** it at exit.  $HEGEL_TMUX names the binary (default: tmux on PATH).
** term_tmux_ready says whether the start worked. */
int  term_tmux_start (int required);
void term_tmux_stop  (void);
int  term_tmux_ready (void);

/* xterm likewise: one X server without a screen and one xterm per test
** binary.  $HEGEL_XTERM and $HEGEL_XVFB name the binaries (default: xterm
** and Xvfb on PATH). */
int  term_xterm_start (int required);
void term_xterm_stop  (void);
int  term_xterm_ready (void);

#ifdef __cplusplus
}
#endif

#endif
