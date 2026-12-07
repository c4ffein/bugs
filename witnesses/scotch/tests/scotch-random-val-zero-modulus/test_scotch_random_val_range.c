/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test draws values from the global pseudo-random generator
**  with SCOTCH_randomVal (randmax), which returns a value in the range
**  [0;randmax[.
**
**  For a positive randmax, every value must be in the range. For a
**  zero or negative randmax, the range is empty: the routine must
**  return, and must not return a positive value, which a caller would
**  take for a value of the range.
**
**  Usage: test_scotch_random_val_range randmax
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define RANDNBR                     16

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Num          randmax;
  SCOTCH_Num          randval;
  int                 randnum;

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s randmax", argv[0]);
    exit (EXIT_FAILURE);
  }
  randmax = (SCOTCH_Num) atol (argv[1]);

  SCOTCH_randomReset ();
  for (randnum = 0; randnum < RANDNBR; randnum ++) {
    randval = SCOTCH_randomVal (randmax);
    if (((randmax >  0) && ((randval < 0) || (randval >= randmax))) ||
        ((randmax <= 0) && (randval > 0))) {
      SCOTCH_errorPrint ("main: SCOTCH_randomVal (%ld) returned %ld", (long) randmax, (long) randval);
      exit (EXIT_FAILURE);
    }
  }

  exit (EXIT_SUCCESS);
}
