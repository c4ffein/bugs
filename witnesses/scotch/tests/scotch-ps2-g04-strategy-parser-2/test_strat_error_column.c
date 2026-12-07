/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test parses a mapping strategy string that has an error in
**  it, once on a single line and then with a line break before the
**  error, and checks that the line and the column of the error
**  message follow: the line break adds one to the line number, and
**  the column is counted from the start of the new line in the same
**  way as it is from the start of the string.
**
**  The messages are read by means of the error routines of this
**  program, which take the place of the ones of the libScotch error
**  library.
*/

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define ERRBUFSIZ                   1024

/*
**  The static variables.
*/

static const char *         progptr = "test_strat_error_column";
static char                 errbuftab[ERRBUFSIZ]; /* First message that gives a position */

static const char *         strastrtab[] = {      /* The parameter name "x" is not valid               */
                              "r{sep=m{asc=b{x}}}", /* On a single line                                */
                              "\nr{sep=m{asc=b{x}}}", /* Same, on a second line                        */
                              "r{\nsep=m{asc=b{x}}}" }; /* Same, with two characters left on line one  */
static const int            stralintab[] = { 1, 2, 2 }; /* Line of the error                           */
static const int            strashftab[] = { 0, 0, 2 }; /* Characters of line one before the line break */

/*******************************/
/*                             */
/* The error handling routines */
/*                             */
/*******************************/

void
SCOTCH_errorProg (
const char * const          progstr)
{
  progptr = progstr;
}

void
SCOTCH_errorPrint (
const char * const          errstr,
...)
{
  char                bufftab[ERRBUFSIZ];
  va_list             errlist;

  va_start  (errlist, errstr);
  vsnprintf (bufftab, ERRBUFSIZ, errstr, errlist);
  va_end    (errlist);

  fprintf (stderr, "%s: ERROR: %s\n", progptr, bufftab);
  if ((errbuftab[0] == '\0') && (strstr (bufftab, ", line ") != NULL))
    strcpy (errbuftab, bufftab);
}

void
SCOTCH_errorPrintW (
const char * const          errstr,
...)
{
  va_list             errlist;

  fprintf  (stderr, "%s: WARNING: ", progptr);
  va_start (errlist, errstr);
  vfprintf (stderr, errstr, errlist);
  va_end   (errlist);
  fprintf  (stderr, "\n");
}

/*********************/
/*                   */
/* The main routine. */
/*                   */
/*********************/

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Strat        stradat;
  const char *        charptr;
  int                 linetab[3];
  int                 colutab[3];
  int                 i;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 1) {
    SCOTCH_errorPrint ("usage: %s", argv[0]);
    exit (EXIT_FAILURE);
  }

  for (i = 0; i < 3; i ++) {
    errbuftab[0] = '\0';

    if (SCOTCH_stratInit (&stradat) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize strategy");
      exit (EXIT_FAILURE);
    }
    o = SCOTCH_stratGraphMap (&stradat, strastrtab[i]); /* Error messages are expected */
    SCOTCH_stratExit (&stradat);

    if (o == 0) {
      SCOTCH_errorPrint ("main: invalid strategy accepted (%d)", i);
      exit (EXIT_FAILURE);
    }
    if (((charptr = strstr (errbuftab, ", line ")) == NULL) ||
        (sscanf (charptr, ", line %d, column %d", &linetab[i], &colutab[i]) != 2)) {
      SCOTCH_errorPrint ("main: no line and column in error message (%d)", i);
      exit (EXIT_FAILURE);
    }
  }

  o = 0;
  for (i = 0; i < 3; i ++) {
    if (linetab[i] != stralintab[i]) {
      SCOTCH_errorPrint ("main: error reported at line %d instead of %d (%d)",
                         linetab[i], stralintab[i], i);
      o = 1;
    }
    if (colutab[i] != (colutab[0] - strashftab[i])) { /* Same way of counting on every line */
      SCOTCH_errorPrint ("main: error reported at line %d, column %d, instead of column %d (%d)",
                         linetab[i], colutab[i], colutab[0] - strashftab[i], i);
      o = 1;
    }
  }

  exit ((o == 0) ? EXIT_SUCCESS : EXIT_FAILURE);
}
