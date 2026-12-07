/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test gives SCOTCH_stratGraphBipart() a strategy string that
**  is not valid and checks that the string is refused, with an error
**  message, and that a message that starts with the name of a routine
**  of the library interface starts with the name of the routine that
**  was called.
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

#define TESTSTRINGIFY2(n)           #n
#define TESTSTRINGIFY(n)            TESTSTRINGIFY2 (n) /* Name of the routine, also when the library names are renamed */

/*
**  The static variables.
*/

static const char *         progptr = "test_strat_graph_bipart_error";
static int                  errnbr  = 0;          /* Number of error messages                              */
static char                 errbuftab[ERRBUFSIZ]; /* Name of an interface routine that starts a message, if any */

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
  char *              charptr;
  va_list             errlist;

  va_start  (errlist, errstr);
  vsnprintf (bufftab, ERRBUFSIZ, errstr, errlist);
  va_end    (errlist);

  fprintf (stderr, "%s: ERROR: %s\n", progptr, bufftab);

  errnbr ++;
  if ((strncmp (bufftab, "SCOTCH_", 7) == 0) &&   /* If message is the one of an interface routine */
      ((charptr = strchr (bufftab, ':')) != NULL)) {
    *charptr = '\0';
    strcpy (errbuftab, bufftab);                  /* Keep the name it gives */
  }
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
  int                 errnum;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s invalid_bipartitioning_strategy_string", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }

  errnbr       = 0;
  errbuftab[0] = '\0';
  o = SCOTCH_stratGraphBipart (&stradat, argv[1]); /* Error messages are expected */
  errnum = errnbr;
  SCOTCH_stratExit (&stradat);

  if (o == 0) {
    SCOTCH_errorPrint ("main: invalid strategy accepted: \"%s\"", argv[1]);
    exit (EXIT_FAILURE);
  }
  if (errnum == 0) {
    SCOTCH_errorPrint ("main: invalid strategy refused without an error message");
    exit (EXIT_FAILURE);
  }
  if ((errbuftab[0] != '\0') &&
      (strcmp (errbuftab, TESTSTRINGIFY (SCOTCH_stratGraphBipart)) != 0)) {
    SCOTCH_errorPrint ("main: the error of " TESTSTRINGIFY (SCOTCH_stratGraphBipart) "() is reported as the one of \"%s\"", errbuftab);
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
