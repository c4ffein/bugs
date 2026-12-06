/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein */

/* Generators: what a program might write to a terminal, as a list of
** tokens on a small screen.
**
** Every stream mixes BASE tokens, on which the emulators we compare agree
** (runs of one letter, a run that ends exactly at the right margin,
** absolute cursor positioning, CR LF, colour changes), with tokens of ONE
** kind drawn first for the case (`term_kind`): one
** escape sequence or control character, with drawn parameters.  A failure
** is then about that kind, and each kind is its own bug to the shrinker
** (see term_check.h).  Kinds come in families; a test runs one family.
**
** The right margin is the boundary of this domain: after a character in
** the last column the cursor waits there, and what the next byte does to
** that wait is where emulators differ.  A free run of text ends exactly
** there about once in thirty cases (measured: hegel_event in term_check.h),
** too rarely for anything to follow it, so one base token writes up to the
** margin from a known position.  Small screens (2..16 columns) for the same
** reason, and for readable counterexamples. */

#ifndef HEGEL_IRL_MOSH_TERM_GEN_H
#define HEGEL_IRL_MOSH_TERM_GEN_H

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "hegel_c.h"

#define TERM_GEN_MAX_TOKENS 12

typedef enum term_kind {
  /* invisible: change nothing a user can see, on any emulator */
  TERM_SCS_G0,          /* ESC ( B        G0 = ASCII (what it already is) */
  TERM_SCS_G1,          /* ESC ) B        G1 = ASCII */
  TERM_SI,              /* 0x0f           shift in: G0 is the active set */
  TERM_DECSCUSR,        /* CSI Ps SP q    cursor shape */
  TERM_KEYPAD,          /* ESC = / ESC >  keypad mode */
  TERM_PRIVATE_MODE,    /* CSI ? Pm h/l   cursor keys, cursor visibility, focus
                        **                events, bracketed paste, synchronized output */
  TERM_MODIFY_KEYS,     /* CSI > 4 ; Pv m xterm modifyOtherKeys */
  TERM_KITTY_KEYBOARD,  /* CSI > 1 u, CSI < u, CSI = 1 u */
  TERM_OSC_TITLE,       /* OSC 2 ; t BEL / ST */
  /* erase */
  TERM_EL,              /* CSI Ps K       erase in line */
  TERM_ED,              /* CSI Ps J       erase in display */
  TERM_ECH,             /* CSI Ps X       erase characters */
  /* motion */
  TERM_BS, TERM_LF, TERM_CR, TERM_HT,
  TERM_CUU, TERM_CUD, TERM_CUF, TERM_CUB,   /* CSI Ps A / B / C / D */
  TERM_CHA,             /* CSI Ps G       column */
  TERM_VPA,             /* CSI Ps d       row */
  TERM_RI,              /* ESC M          reverse index */
  TERM_IND,             /* ESC D          index */
  TERM_NEL,             /* ESC E          next line */
  TERM_SAVE_RESTORE,    /* ESC 7 / ESC 8  save, restore the cursor */
  /* edit */
  TERM_ICH,             /* CSI Ps @       insert blanks */
  TERM_DCH,             /* CSI Ps P       delete characters */
  TERM_IL,              /* CSI Ps L       insert lines */
  TERM_DL,              /* CSI Ps M       delete lines */
  TERM_SU,              /* CSI Ps S       scroll up */
  TERM_SD,              /* CSI Ps T       scroll down */
  TERM_DECSTBM,         /* CSI Pt ; Pb r  scroll region */
  TERM_KIND_COUNT
} term_kind;

static const char * const term_kind_names[TERM_KIND_COUNT] = {
  "charset G0 (ESC ( B)", "charset G1 (ESC ) B)", "shift in (SI)", "cursor shape (CSI Ps SP q)",
  "keypad mode (ESC = / ESC >)", "private mode (CSI ? Pm h/l)", "modifyOtherKeys (CSI > 4 ; Pv m)",
  "kitty keyboard (CSI > 1 u ...)", "window title (OSC 2)",
  "erase in line (CSI Ps K)", "erase in display (CSI Ps J)", "erase characters (CSI Ps X)",
  "backspace (BS)", "line feed (LF)", "carriage return (CR)", "tab (HT)",
  "cursor up (CSI Ps A)", "cursor down (CSI Ps B)", "cursor forward (CSI Ps C)",
  "cursor back (CSI Ps D)", "cursor column (CSI Ps G)", "cursor row (CSI Ps d)",
  "reverse index (ESC M)", "index (ESC D)", "next line (ESC E)", "save / restore cursor (ESC 7 / 8)",
  "insert blanks (CSI Ps @)", "delete characters (CSI Ps P)", "insert lines (CSI Ps L)",
  "delete lines (CSI Ps M)", "scroll up (CSI Ps S)", "scroll down (CSI Ps T)",
  "scroll region (CSI Pt ; Pb r)",
};

typedef struct term_family {
  const char * name;
  term_kind    first, last;             /* inclusive */
} term_family;

static const term_family term_family_invisible = { "invisible", TERM_SCS_G0, TERM_OSC_TITLE };
static const term_family term_family_erase     = { "erase",     TERM_EL,     TERM_ECH };
static const term_family term_family_motion    = { "motion",    TERM_BS,     TERM_SAVE_RESTORE };
static const term_family term_family_edit      = { "edit",      TERM_ICH,    TERM_DECSTBM };

typedef struct term_stream {
  int             rows, cols;
  term_kind       kind;                 /* the one non-base kind of this case */
  unsigned char * bytes;                /* case memory */
  size_t          n, cap;
  int             ntokens;
  size_t          token_off[TERM_GEN_MAX_TOKENS + 1];   /* [ntokens] == n */
  int             token_is_kind[TERM_GEN_MAX_TOKENS];
} term_stream;

static inline void term_put (hegel_testcase * tc, term_stream * s, const char * fmt, ...) {
  char    tmp[128];
  va_list ap;
  int     len;

  va_start (ap, fmt);
  len = vsnprintf (tmp, sizeof tmp, fmt, ap);
  va_end (ap);
  if (len < 0 || (size_t) len >= sizeof tmp)
    hegel_health_fail ("term_put: token too long");
  if (s->n + (size_t) len + 1 > s->cap) {
    s->cap = (s->cap + (size_t) len + 1) * 2;
    s->bytes = hegel_realloc (tc, s->bytes, s->cap);
  }
  memcpy (s->bytes + s->n, tmp, (size_t) len);
  s->n += (size_t) len;
}

/* One token of the case's kind.  Counts go one past the screen on purpose
** (emulators clamp them), but never so far that the parameter itself is
** the story. */
static inline void term_gen_kind_token (hegel_testcase * tc, term_stream * s) {
  static const int modes[] = { 25, 1, 1004, 2004, 2026 };
  int              rows = s->rows, cols = s->cols;

  switch (s->kind) {
  case TERM_SCS_G0:   term_put (tc, s, "\033(B"); break;
  case TERM_SCS_G1:   term_put (tc, s, "\033)B"); break;
  case TERM_SI:       term_put (tc, s, "\017"); break;
  case TERM_DECSCUSR: term_put (tc, s, "\033[%d q", hegel_draw_int (tc, 0, 6)); break;
  case TERM_KEYPAD:   term_put (tc, s, hegel_draw_bool (tc) ? "\033>" : "\033="); break;
  case TERM_PRIVATE_MODE: {
    int mode = modes[hegel_draw_int (tc, 0, (int) (sizeof modes / sizeof *modes) - 1)];
    term_put (tc, s, "\033[?%d%c", mode, hegel_draw_bool (tc) ? 'l' : 'h');
    break;
  }
  case TERM_MODIFY_KEYS: term_put (tc, s, "\033[>4;%dm", hegel_draw_int (tc, 0, 2)); break;
  case TERM_KITTY_KEYBOARD: {
    static const char * const forms[] = { "\033[>1u", "\033[<u", "\033[=1u" };
    term_put (tc, s, "%s", forms[hegel_draw_int (tc, 0, 2)]);
    break;
  }
  case TERM_OSC_TITLE: term_put (tc, s, hegel_draw_bool (tc) ? "\033]2;t\033\\" : "\033]2;t\007"); break;

  case TERM_EL:  term_put (tc, s, "\033[%dK", hegel_draw_int (tc, 0, 2)); break;
  case TERM_ED:  term_put (tc, s, "\033[%dJ", hegel_draw_int (tc, 0, 2)); break;
  case TERM_ECH: term_put (tc, s, "\033[%dX", hegel_draw_int (tc, 0, cols + 1)); break;

  case TERM_BS:  term_put (tc, s, "\b"); break;
  case TERM_LF:  term_put (tc, s, "\n"); break;
  case TERM_CR:  term_put (tc, s, "\r"); break;
  case TERM_HT:  term_put (tc, s, "\t"); break;
  case TERM_CUU: term_put (tc, s, "\033[%dA", hegel_draw_int (tc, 0, rows + 1)); break;
  case TERM_CUD: term_put (tc, s, "\033[%dB", hegel_draw_int (tc, 0, rows + 1)); break;
  case TERM_CUF: term_put (tc, s, "\033[%dC", hegel_draw_int (tc, 0, cols + 1)); break;
  case TERM_CUB: term_put (tc, s, "\033[%dD", hegel_draw_int (tc, 0, cols + 1)); break;
  case TERM_CHA: term_put (tc, s, "\033[%dG", hegel_draw_int (tc, 0, cols + 1)); break;
  case TERM_VPA: term_put (tc, s, "\033[%dd", hegel_draw_int (tc, 0, rows + 1)); break;
  case TERM_RI:  term_put (tc, s, "\033M"); break;
  case TERM_IND: term_put (tc, s, "\033D"); break;
  case TERM_NEL: term_put (tc, s, "\033E"); break;
  case TERM_SAVE_RESTORE: term_put (tc, s, hegel_draw_bool (tc) ? "\0338" : "\0337"); break;

  case TERM_ICH: term_put (tc, s, "\033[%d@", hegel_draw_int (tc, 0, cols + 1)); break;
  case TERM_DCH: term_put (tc, s, "\033[%dP", hegel_draw_int (tc, 0, cols + 1)); break;
  case TERM_IL:  term_put (tc, s, "\033[%dL", hegel_draw_int (tc, 0, rows + 1)); break;
  case TERM_DL:  term_put (tc, s, "\033[%dM", hegel_draw_int (tc, 0, rows + 1)); break;
  case TERM_SU:  term_put (tc, s, "\033[%dS", hegel_draw_int (tc, 0, rows + 1)); break;
  case TERM_SD:  term_put (tc, s, "\033[%dT", hegel_draw_int (tc, 0, rows + 1)); break;
  case TERM_DECSTBM: {
    int top = hegel_draw_int (tc, 1, rows);
    term_put (tc, s, "\033[%d;%dr", top, hegel_draw_int (tc, top, rows));
    break;
  }
  case TERM_KIND_COUNT: break;
  }
}

/* Base tokens, simplest first: the shrinker turns what it can into text. */
enum { TERM_TOK_TEXT, TERM_TOK_KIND, TERM_TOK_ROW_END, TERM_TOK_CUP, TERM_TOK_NEWLINE, TERM_TOK_SGR,
       TERM_TOK_COUNT };

static inline void term_gen_token (hegel_testcase * tc, term_stream * s, int index) {
  static const char * const sgr[] = { "\033[m", "\033[1m", "\033[7m",
                                      "\033[38;2;85;85;85m", "\033[48;5;17m" };
  int tok = hegel_draw_int (tc, 0, TERM_TOK_COUNT - 1);

  s->token_off[index] = s->n;
  s->token_is_kind[index] = tok == TERM_TOK_KIND;
  switch (tok) {
  case TERM_TOK_TEXT: {                 /* one letter, 1 .. 2 rows' worth */
    int len = hegel_draw_int (tc, 1, 2 * s->cols);
    int ch  = hegel_draw_int (tc, 'a', 'z');
    for (int i = 0; i < len; i++)
      term_put (tc, s, "%c", ch);
    break;
  }
  case TERM_TOK_KIND:
    term_gen_kind_token (tc, s);
    break;
  case TERM_TOK_ROW_END: {              /* go somewhere, write to the end of that row */
    int row = hegel_draw_int (tc, 1, s->rows);
    int col = hegel_draw_int (tc, 1, s->cols);
    int ch  = hegel_draw_int (tc, 'a', 'z');
    term_put (tc, s, "\033[%d;%dH", row, col);
    for (int i = col; i <= s->cols; i++)
      term_put (tc, s, "%c", ch);
    break;
  }
  case TERM_TOK_CUP: {
    int row = hegel_draw_int (tc, 1, s->rows);
    term_put (tc, s, "\033[%d;%dH", row, hegel_draw_int (tc, 1, s->cols));
    break;
  }
  case TERM_TOK_NEWLINE:
    term_put (tc, s, "\r\n");
    break;
  default:
    term_put (tc, s, "%s", sgr[hegel_draw_int (tc, 0, (int) (sizeof sgr / sizeof *sgr) - 1)]);
    break;
  }
}

/* A screen size, one kind of the family, then 1..TERM_GEN_MAX_TOKENS tokens.
** Two rows at least: tmux mis-scrolls a one-row pane ("abc" on 2x1 leaves
** "cb"), and an oracle has to be right. */
static inline void term_gen_stream (hegel_testcase * tc, const term_family * family,
                                    term_stream * s)
{
  memset (s, 0, sizeof *s);
  s->cols = hegel_draw_int (tc, 2, 16);
  s->rows = hegel_draw_int (tc, 2, 6);
  s->kind = (term_kind) hegel_draw_int (tc, (int) family->first, (int) family->last);
  s->cap = 64;
  s->bytes = hegel_alloc (tc, s->cap);

  s->ntokens = hegel_draw_int (tc, 1, TERM_GEN_MAX_TOKENS);
  hegel_start_span (tc, HEGEL_SPAN_LIST);
  for (int i = 0; i < s->ntokens; i++) {
    hegel_start_span (tc, HEGEL_SPAN_LIST_ELEMENT);
    term_gen_token (tc, s, i);
    hegel_stop_span (tc, 0);
  }
  hegel_stop_span (tc, 0);
  s->token_off[s->ntokens] = s->n;
}

#endif
