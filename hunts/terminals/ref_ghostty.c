/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein */

/* The ghostty backend of term.h: Ghostty's terminal emulation core through
** libghostty-vt's C API (<ghostty/vt.h>), in process.  No PTY, no window,
** no renderer: a terminal object, the bytes, then the active area read back
** one cell at a time.
**
** Advisory backend (see term.h): it never decides a verdict.
**
** Library and headers come from ref_ghostty.fetch.sh, which builds them
** under hunts/.cache/terminals/ghostty-vt@<sha12> (the prefix) and
** prints the archive's path.  Compile with
**   -DGHOSTTY_STATIC -I<prefix>/include
** and link <prefix>/lib/libghostty-vt.a (the static archive needs no other
** library than libc). */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <ghostty/vt.h>

#include "term.h"

/* What the screen model shows for one cell. */
static char cell_char (GhosttyCell cell) {
  bool                  has_text = false;
  uint32_t              cp = 0;
  GhosttyCellContentTag tag = GHOSTTY_CELL_CONTENT_CODEPOINT;

  if (ghostty_cell_get (cell, GHOSTTY_CELL_DATA_HAS_TEXT, &has_text) != GHOSTTY_SUCCESS)
    return '?';
  if (!has_text)
    return ' ';
  if (ghostty_cell_get (cell, GHOSTTY_CELL_DATA_CONTENT_TAG, &tag) != GHOSTTY_SUCCESS ||
      ghostty_cell_get (cell, GHOSTTY_CELL_DATA_CODEPOINT, &cp) != GHOSTTY_SUCCESS)
    return '?';
  /* A base character with combining marks is not what ASCII shows. */
  if (tag != GHOSTTY_CELL_CONTENT_CODEPOINT)
    return '?';
  if (cp == 0)
    return ' ';
  return (cp >= 0x20 && cp <= 0x7e) ? (char) cp : '?';
}

int term_ghostty_run (const unsigned char * bytes, size_t n,
                      int rows, int cols, term_screen * out) {
  GhosttyTerminal term = NULL;
  uint16_t        cur_x = 0, cur_y = 0;
  bool            pending = false;
  int             ret = -1;

  if (out == NULL || rows < 1 || cols < 1 || rows > TERM_MAX_ROWS || cols > TERM_MAX_COLS)
    return -1;
  if (ghostty_terminal_new (NULL, &term, (uint16_t) cols, (uint16_t) rows) != GHOSTTY_SUCCESS)
    return -1;

  /* No WRITE_PTY callback is installed: replies (device status, ...) are
  ** dropped, as term.h's model has no return channel. */
  if (n > 0)
    ghostty_terminal_vt_write (term, (const uint8_t *) bytes, n);

  out->rows = rows;
  out->cols = cols;
  for (int r = 0; r < rows; r++) {
    for (int c = 0; c < cols; c++) {
      GhosttyGridRef ref = { 0 };
      GhosttyCell    cell = 0;
      GhosttyPoint   pt = {
        .tag = GHOSTTY_POINT_TAG_ACTIVE,
        .value = { .coordinate = { .x = (uint16_t) c, .y = (uint32_t) r } },
      };

      if (ghostty_terminal_grid_ref (term, pt, &ref) != GHOSTTY_SUCCESS ||
          ghostty_grid_ref_cell (&ref, &cell) != GHOSTTY_SUCCESS)
        goto done;
      out->cell[r][c] = cell_char (cell);
    }
    out->cell[r][cols] = '\0';
  }

  if (ghostty_terminal_get (term, GHOSTTY_TERMINAL_DATA_CURSOR_X, &cur_x) != GHOSTTY_SUCCESS ||
      ghostty_terminal_get (term, GHOSTTY_TERMINAL_DATA_CURSOR_Y, &cur_y) != GHOSTTY_SUCCESS)
    goto done;
  out->cur_row = cur_y;
  /* Ghostty keeps a pending-wrap cursor on the last column already; the
  ** clamp only guards the contract. */
  out->cur_col = cur_x < cols ? cur_x : cols - 1;
  if (ghostty_terminal_get (term, GHOSTTY_TERMINAL_DATA_CURSOR_PENDING_WRAP, &pending) ==
      GHOSTTY_SUCCESS)
    out->pending_wrap = pending ? 1 : 0;
  else
    out->pending_wrap = -1;
  ret = 0;

done:
  ghostty_terminal_free (term);
  return ret;
}
