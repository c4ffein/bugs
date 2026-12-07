/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test parses a mapping strategy string in which a method
**  parameter is given twice, and checks that the strategy obtained is
**  the one of the string that only has the second value, by comparing
**  what SCOTCH_stratSave() writes for each. Run with LeakSanitizer,
**  it also checks that the first value is freed with the strategy.
**
**  Usage: test_strat_param_twice strategy_string_twice strategy_string_once
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define STRATBUFSIZ                 4096

/* This routine parses a mapping strategy
** string and saves the strategy into a
** string buffer. It exits on error.
*/

static
void
stratParseSave (
const char * const          straptr,
char * const                buffptr)
{
  SCOTCH_Strat        stradat;
  FILE *              fileptr;
  size_t              bufflen;

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratGraphMap (&stradat, straptr) != 0) {
    SCOTCH_errorPrint ("main: cannot parse strategy \"%s\"", straptr);
    exit (EXIT_FAILURE);
  }

  if ((fileptr = tmpfile ()) == NULL) {
    SCOTCH_errorPrint ("main: cannot open temporary file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratSave (&stradat, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot save strategy \"%s\"", straptr);
    exit (EXIT_FAILURE);
  }
  rewind (fileptr);
  bufflen = fread (buffptr, 1, STRATBUFSIZ - 1, fileptr);
  buffptr[bufflen] = '\0';
  fclose (fileptr);

  SCOTCH_stratExit (&stradat);
}

int
main (
int                 argc,
char *              argv[])
{
  char                bufftab[2][STRATBUFSIZ];

  SCOTCH_errorProg (argv[0]);

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s strategy_string_twice strategy_string_once", argv[0]);
    exit (EXIT_FAILURE);
  }

  stratParseSave (argv[1], bufftab[0]);
  stratParseSave (argv[2], bufftab[1]);

  if (strcmp (bufftab[0], bufftab[1]) != 0) {
    SCOTCH_errorPrint ("main: strategies differ: \"%s\" and \"%s\"", bufftab[0], bufftab[1]);
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
