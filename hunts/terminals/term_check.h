/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein */

/* The property: after any generated stream, mosh shows what the oracle
** shows — same text on every row, cursor on the same cell.
**
** The oracle is xterm or tmux: TERM_ORACLE, defined by the test file before
** it includes this header ("tmux" when it does not).  It alone decides pass
** or fail.  The other emulators are asked only when the two differ, and
** their answers go into the report next to the two screens: "= xterm" on
** all of them says mosh is alone, "= mosh" says the oracle may be the odd
** one out and the failure wants a second look before it is called a mosh
** bug.
**
** One failure origin per kind of token (term_gen.h), so a run reports and
** shrinks "wrong after an erase" and "wrong after a backspace" as two bugs
** (HEGEL_REPORT_MULTIPLE_FAILURES=1 to see them all). */

#ifndef HEGEL_IRL_MOSH_TERM_CHECK_H
#define HEGEL_IRL_MOSH_TERM_CHECK_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hegel_c.h"
#include "term.h"
#include "term_gen.h"

static inline int term_screens_equal (const term_screen * a, const term_screen * b) {
  if (a->cur_row != b->cur_row || a->cur_col != b->cur_col)
    return 0;
  for (int r = 0; r < a->rows; r++)
    if (strcmp (a->cell[r], b->cell[r]) != 0)
      return 0;
  return 1;
}

static inline void term_note_screen (hegel_testcase * tc, const char * name,
                                     const term_screen * s)
{
  char line[TERM_MAX_COLS + 96];

  snprintf (line, sizeof line, "%s: cursor row %d col %d%s", name, s->cur_row, s->cur_col,
            s->pending_wrap == 1 ? ", waiting to wrap" : "");
  hegel_note (tc, line);
  for (int r = 0; r < s->rows; r++) {
    snprintf (line, sizeof line, "    |%s|", s->cell[r]);
    hegel_note (tc, line);
  }
}

/* The stream as the argument of a shell printf: a line someone can paste
** into the terminal under suspicion. */
static inline void term_note_stream (hegel_testcase * tc, const term_stream * s) {
  char   line[2048];                    /* 12 tokens of at most 32 bytes, escaped */
  size_t len;

  for (int i = 0; i < s->ntokens; i++) {
    len = (size_t) snprintf (line, sizeof line, "  token %d%s: ", i + 1,
                             s->token_is_kind[i] ? " *" : "");
    for (size_t k = s->token_off[i]; k < s->token_off[i + 1] && len + 8 < sizeof line; k++) {
      unsigned char b = s->bytes[k];
      if (b == 0x1b)
        len += (size_t) snprintf (line + len, sizeof line - len, "ESC ");
      else if (b > 0x20 && b < 0x7f)
        line[len++] = (char) b;
      else
        len += (size_t) snprintf (line + len, sizeof line - len, "<%02x>", b);
    }
    line[len] = '\0';
    hegel_note (tc, line);
  }

  len = (size_t) snprintf (line, sizeof line, "  printf '");
  for (size_t k = 0; k < s->n && len + 8 < sizeof line; k++) {
    unsigned char b = s->bytes[k];
    if (b == '\\' || b == '%')
      len += (size_t) snprintf (line + len, sizeof line - len, "%c%c", b, b);
    else if (b == '\'')
      len += (size_t) snprintf (line + len, sizeof line - len, "\\047");
    else if (b >= 0x20 && b < 0x7f)
      line[len++] = (char) b;
    else
      len += (size_t) snprintf (line + len, sizeof line - len, "\\%03o", b);
  }
  snprintf (line + len, sizeof line - len, "'");
  hegel_note (tc, line);
}

#ifndef TERM_ORACLE
#define TERM_ORACLE "tmux"
#endif

typedef struct term_ref {
  const char * name;
  term_run_fn  run;
  int       (* ready) (void);           /* NULL: nothing to start */
} term_ref;

static const term_ref term_refs[] = {
  { "xterm", term_xterm_run, term_xterm_ready },
  { "tmux", term_tmux_run, term_tmux_ready },
#ifdef TERM_HAVE_VTERM
  { "libvterm", term_vterm_run, NULL },
#endif
#ifdef TERM_HAVE_ALACRITTY
  { "alacritty", term_alacritty_run, NULL },
#endif
#ifdef TERM_HAVE_GHOSTTY
  { "ghostty", term_ghostty_run, NULL },
#endif
  { NULL, NULL, NULL }
};

static inline const term_ref * term_oracle (void) {
  const term_ref * r = term_refs;

  while (strcmp (r->name, TERM_ORACLE) != 0)
    r++;
  return r;
}

/* The body of every test of this target. */
static inline void term_check (hegel_testcase * tc, const term_family * family) {
  const term_ref * oracle = term_oracle ();
  term_stream      s;
  term_screen      mosh, ref, other;
  char             line[160], origin[160];
  int              with_ref = 0, with_mosh = 0, asked = 0;

  term_gen_stream (tc, family, &s);

  /* Did a token of the case's kind arrive while mosh's cursor was waiting
  ** to wrap?  That is the state most differences need; HEGEL_STATISTICS=1
  ** shows how often the generator gets there. */
  for (int i = 0; i < s.ntokens; i++)
    if (s.token_is_kind[i]
        && term_mosh_run (s.bytes, s.token_off[i], s.rows, s.cols, &mosh) == 0
        && mosh.pending_wrap == 1) {
      hegel_event (tc, "a token of the kind met a cursor waiting to wrap");
      break;
    }

  if (term_mosh_run (s.bytes, s.n, s.rows, s.cols, &mosh) != 0)
    hegel_health_fail ("the mosh adapter refused the screen size");
  if (oracle->run (s.bytes, s.n, s.rows, s.cols, &ref) != 0)
    hegel_health_fail ("the oracle (" TERM_ORACLE ") did not answer: is it still running?");
  if (term_screens_equal (&mosh, &ref))
    return;

  snprintf (line, sizeof line, "%d columns x %d rows, kind: %s", s.cols, s.rows,
            term_kind_names[s.kind]);
  hegel_note (tc, line);
  term_note_stream (tc, &s);
  term_note_screen (tc, "mosh", &mosh);
  term_note_screen (tc, TERM_ORACLE, &ref);
  for (const term_ref * a = term_refs; a->name != NULL; a++) {
    const char * says;

    if (a == oracle || (a->ready != NULL && ! a->ready ()))
      continue;
    if (a->run (s.bytes, s.n, s.rows, s.cols, &other) != 0)
      says = "could not run";
    else {
      asked++;
      if (term_screens_equal (&other, &ref)) {
        says = "= " TERM_ORACLE;
        with_ref++;
      } else if (term_screens_equal (&other, &mosh)) {
        says = "= mosh";
        with_mosh++;
      } else
        says = "differs from both:";
    }
    snprintf (line, sizeof line, "%s %s", a->name, says);
    if (says[0] == 'd')
      term_note_screen (tc, line, &other);
    else
      hegel_note (tc, line);
  }
  if (asked > 0) {
    snprintf (line, sizeof line, "advisory: %d of %d with " TERM_ORACLE ", %d with mosh%s",
              with_ref, asked, with_mosh,
              with_ref == asked ? " -- mosh is alone"
              : with_ref == 0 ? " -- " TERM_ORACLE " is alone, check before blaming mosh" : "");
    hegel_note (tc, line);
  }

  snprintf (origin, sizeof origin, "hunts/terminals %s: %s", family->name, term_kind_names[s.kind]);
  hegel_fail_with_origin (origin, "mosh and " TERM_ORACLE
                                  " show different screens for the same bytes");
}

/* main() of a test binary.  `cases` unless HEGEL_TEST_CASES says otherwise
** (loops and CI set it); exit 2, not a failure, when the oracle cannot
** start.  xterm and tmux are both started: the one that is not the oracle
** advises, when it is there. */
static inline int term_main (void (*fn) (hegel_testcase *), uint64_t cases) {
  hegel_run_options o = { .test_cases = cases };
  const char *      env = getenv ("HEGEL_TEST_CASES");
  int               xterm_is_oracle = strcmp (TERM_ORACLE, "xterm") == 0;

  if (env != NULL && *env != '\0')
    o.test_cases = 0;
  /* Asked for every failure: keep generating after the first one, or the
  ** kinds the run had not reached yet are never tried. */
  env = getenv ("HEGEL_REPORT_MULTIPLE_FAILURES");
  if (env != NULL && *env != '\0' && strcmp (env, "0") != 0)
    o.stop_on_first_failure = HEGEL_OFF;
  if (term_xterm_start (xterm_is_oracle) != 0 && xterm_is_oracle)
    return 2;
  if (term_tmux_start (! xterm_is_oracle) != 0 && ! xterm_is_oracle)
    return 2;
  return hegel_run_test_with (fn, &o);
}

#endif
