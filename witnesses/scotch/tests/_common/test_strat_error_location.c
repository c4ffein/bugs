/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test parses a mapping strategy string that has an error in
**  it and checks the position that the error message gives: the line
**  of the error and, when a column is given, its column and the text
**  that the message quotes, which must be the string from that
**  position on.
**
**  The message is read by means of the error routines of this
**  program, which take the place of the ones of the libScotch error
**  library.
**
**  usage: test_strat_error_location invalid_strategy_string line [column]
**    line   : line of the error, from 1
**    column : column of the error on that line, from 1
*/

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define ERRBUFSIZ                   4096

/*
**  The static variables.
*/

static const char *         progptr = "test_strat_error_location";
static char                 errbuftab[ERRBUFSIZ]; /* First message that gives a position */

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
  const char *        strastr;                    /* Strategy string                          */
  const char *        charptr;
  const char *        textptr;                    /* Text quoted by the message               */
  size_t              textlen;
  int                 linenum;                    /* Position given by the message            */
  int                 colunum;
  int                 linewnt;                    /* Position wanted                          */
  int                 coluwnt;
  int                 i;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 3) && (argc != 4)) {
    SCOTCH_errorPrint ("usage: %s invalid_strategy_string line [column]", argv[0]);
    exit (EXIT_FAILURE);
  }
  strastr = argv[1];
  linewnt = atoi (argv[2]);
  coluwnt = (argc == 4) ? atoi (argv[3]) : 0;

  errbuftab[0] = '\0';
  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  o = SCOTCH_stratGraphMap (&stradat, strastr);   /* Error messages are expected */
  SCOTCH_stratExit (&stradat);

  if (o == 0) {
    SCOTCH_errorPrint ("main: invalid strategy accepted");
    exit (EXIT_FAILURE);
  }
  if (((charptr = strstr (errbuftab, ", line ")) == NULL) ||
      (sscanf (charptr, ", line %d, column %d", &linenum, &colunum) != 2)) {
    SCOTCH_errorPrint ("main: no line and column in error message");
    exit (EXIT_FAILURE);
  }

  if (linenum != linewnt) {
    SCOTCH_errorPrint ("main: error reported at line %d instead of %d", linenum, linewnt);
    exit (EXIT_FAILURE);
  }
  if (coluwnt == 0)                               /* If line only is checked */
    exit (EXIT_SUCCESS);

  if (colunum != coluwnt) {
    SCOTCH_errorPrint ("main: error reported at column %d instead of %d", colunum, coluwnt);
    exit (EXIT_FAILURE);
  }

  for (i = 1, charptr = strastr; i < linewnt; i ++) /* Find start of line of error in string */
    charptr = strchr (charptr, '\n') + 1;
  charptr += coluwnt - 1;                         /* What string holds from position of error */

  if ((textptr = strstr (errbuftab, ", before \"")) != NULL) /* Message ends by quoting string from position on */
    textptr += strlen (", before \"");
  else if ((textptr = strstr (errbuftab, ", at \"")) != NULL)
    textptr += strlen (", at \"");
  else {
    SCOTCH_errorPrint ("main: no text quoted in error message");
    exit (EXIT_FAILURE);
  }
  textlen = strlen (textptr);
  if ((textlen < 1) || (textptr[textlen - 1] != '"') ||
      (strlen (charptr) != (textlen - 1)) ||
      (strncmp (textptr, charptr, textlen - 1) != 0)) {
    SCOTCH_errorPrint ("main: error message quotes \"%s instead of \"%s\"", textptr, charptr);
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
