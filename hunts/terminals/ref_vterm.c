/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein */

/* Advisory reference: libvterm, the emulator behind neovim's :terminal.
** In-process, a few microseconds a case.  libvterm keeps its pending-wrap
** state ("at phantom") private, so pending_wrap is -1. */

#include <vterm.h>

#include "term.h"

int term_vterm_run (const unsigned char * bytes, size_t n,
                    int rows, int cols, term_screen * out)
{
  VTerm *       vt;
  VTermScreen * screen;
  VTermPos      pos;

  if (rows < 1 || rows > TERM_MAX_ROWS || cols < 1 || cols > TERM_MAX_COLS)
    return -1;
  vt = vterm_new (rows, cols);
  if (vt == NULL)
    return -1;
  vterm_set_utf8 (vt, 1);
  screen = vterm_obtain_screen (vt);
  vterm_screen_reset (screen, 1);
  vterm_input_write (vt, (const char *) bytes, n);

  vterm_state_get_cursorpos (vterm_obtain_state (vt), &pos);
  out->rows = rows;
  out->cols = cols;
  out->cur_row = pos.row;
  out->cur_col = pos.col >= cols ? cols - 1 : pos.col;
  out->pending_wrap = -1;
  for (int r = 0; r < rows; r++) {
    for (int c = 0; c < cols; c++) {
      VTermScreenCell cell;
      VTermPos        at = { .row = r, .col = c };

      if (! vterm_screen_get_cell (screen, at, &cell) || cell.chars[0] == 0)
        out->cell[r][c] = ' ';
      else if (cell.chars[1] == 0 && cell.chars[0] >= 0x20 && cell.chars[0] <= 0x7e)
        out->cell[r][c] = (char) cell.chars[0];
      else
        out->cell[r][c] = '?';
    }
    out->cell[r][cols] = '\0';
  }
  vterm_free (vt);
  return 0;
}
