/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test saves a strategy that was initialized and never set,
**  which is the strategy that the computation routines take as their
**  default one, and checks that SCOTCH_stratSave() returns: whether it
**  writes nothing, writes a strategy or reports an error is up to the
**  library.
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Strat        stradat;
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 1) {
    SCOTCH_errorPrint ("usage: %s", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }

  if ((fileptr = tmpfile ()) == NULL) {
    SCOTCH_errorPrint ("main: cannot open temporary file");
    exit (EXIT_FAILURE);
  }
  SCOTCH_stratSave (&stradat, fileptr);           /* An error message may be printed */
  fclose (fileptr);

  SCOTCH_stratExit (&stradat);

  exit (EXIT_SUCCESS);
}
