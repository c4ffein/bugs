/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein */

/* The code under test: mosh's own parser and terminal emulator, the part of
** mosh-server that interprets what a program writes (src/terminal/ of a
** pinned checkout, compiled as is).  No network, no client, no prediction:
** bytes in, framebuffer out.  The loop is Terminal::Complete::act's.
**
** mosh is GPL-3.0-or-later; a test binary linking it is a combined work.
** Nothing of mosh is copied here, and the binaries are never distributed. */

#include <clocale>
#include <string>

#include "parser.h"
#include "terminal.h"

#include "term.h"

extern "C" int term_mosh_run (const unsigned char * bytes, size_t n,
                              int rows, int cols, term_screen * out)
{
  static bool locale_set = false;

  if (rows < 1 || rows > TERM_MAX_ROWS || cols < 1 || cols > TERM_MAX_COLS)
    return -1;
  if (! locale_set) {                   /* mosh measures characters with wcwidth */
    setlocale (LC_CTYPE, "C.UTF-8");
    locale_set = true;
  }

  Terminal::Emulator emu (cols, rows);
  Parser::UTF8Parser parser;
  Parser::Actions    actions;

  for (size_t i = 0; i < n; i++) {
    parser.input ((char) bytes[i], actions);
    for (Parser::Actions::iterator it = actions.begin (); it != actions.end (); it++)
      (**it).act_on_terminal (&emu);
    actions.clear ();
  }

  const Terminal::Framebuffer & fb = emu.get_fb ();
  out->rows = rows;
  out->cols = cols;
  out->cur_row = fb.ds.get_cursor_row ();
  out->cur_col = fb.ds.get_cursor_col ();
  out->pending_wrap = fb.ds.next_print_will_wrap ? 1 : 0;
  for (int r = 0; r < rows; r++) {
    for (int c = 0; c < cols; c++) {
      std::string g;
      fb.get_cell (r, c)->print_grapheme (g);
      if (g.empty ())
        out->cell[r][c] = ' ';
      else if (g.size () == 1 && g[0] >= 0x20 && g[0] <= 0x7e)
        out->cell[r][c] = g[0];
      else
        out->cell[r][c] = '?';
    }
    out->cell[r][cols] = '\0';
  }
  return 0;
}
