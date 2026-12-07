/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test draws values from the global pseudo-random generator
**  with SCOTCH_randomVal(), in three situations:
**
**    first : as the very first call to the library
**    reset : after SCOTCH_randomReset()
**    load  : after SCOTCH_randomLoad() of the given state file
**
**  The values must be in the range, and must not all be the same: a
**  generator that was never initialized, or the state of which was
**  loaded from a file, must not be stuck on one value. A state file
**  that SCOTCH_randomLoad() rejects cannot do harm: the test then
**  succeeds.
**
**  Usage: test_scotch_random_start first|reset|load [state_file]
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define RANDMAX                     1000
#define RANDNBR                     16

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Num          randtab[RANDNBR];
  FILE *              fileptr;
  int                 randnum;
  int                 samenbr;

  SCOTCH_errorProg (argv[0]);

  if ((argc < 2) ||
      ((strcmp (argv[1], "first") != 0) && (strcmp (argv[1], "reset") != 0) &&
       ((strcmp (argv[1], "load") != 0) || (argc != 3)))) {
    SCOTCH_errorPrint ("usage: %s first|reset|load [state_file]", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (argv[1][0] == 'r')
    SCOTCH_randomReset ();
  else if (argv[1][0] == 'l') {
    if ((fileptr = fopen (argv[2], "r")) == NULL) {
      SCOTCH_errorPrint ("main: cannot open state file");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_randomLoad (fileptr) != 0)         /* A state that is not loaded is not used */
      exit (EXIT_SUCCESS);
    fclose (fileptr);
  }

  for (randnum = 0, samenbr = 1; randnum < RANDNBR; randnum ++) {
    randtab[randnum] = SCOTCH_randomVal (RANDMAX);
    if ((randtab[randnum] < 0) || (randtab[randnum] >= RANDMAX)) {
      SCOTCH_errorPrint ("main: SCOTCH_randomVal (%d) returned %ld", RANDMAX, (long) randtab[randnum]);
      exit (EXIT_FAILURE);
    }
    if ((randnum > 0) && (randtab[randnum] == randtab[0]))
      samenbr ++;
  }
  if (samenbr == RANDNBR) {
    SCOTCH_errorPrint ("main: the %d values drawn by SCOTCH_randomVal (%d) %s are all %ld", RANDNBR, RANDMAX,
                       (argv[1][0] == 'f') ? "before any other call" :
                       (argv[1][0] == 'r') ? "after SCOTCH_randomReset ()" : "after SCOTCH_randomLoad () accepted the state file",
                       (long) randtab[0]);
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
