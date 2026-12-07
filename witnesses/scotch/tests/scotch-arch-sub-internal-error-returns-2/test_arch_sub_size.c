/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test is meant to be linked with a library_arch.c the internal
**  integers of which do not have the size of SCOTCH_Num (see check.sh).
**  All the SCOTCH_arch* routines of such a library report an internal
**  error.  The test checks that SCOTCH_archSub() returns the error value
**  that the manual documents: "SCOTCH_archSub returns 0 if the target
**  sub-architecture has been successfully built, and 1 else".
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Arch         orgarchdat;
  SCOTCH_Arch         subarchdat;
  SCOTCH_Num          vnumtab[2] = { 0, 1 };
  int                 o;

  SCOTCH_errorProg (argv[0]);

  memset (&orgarchdat, 0, sizeof (SCOTCH_Arch));
  memset (&subarchdat, 0, sizeof (SCOTCH_Arch));

  if (SCOTCH_archCmplt (&orgarchdat, 4) == 0) {   /* If size mismatch not detected: not the library the test is for */
    SCOTCH_errorPrint ("main: integer size mismatch not detected");
    exit (77);
  }

  o = SCOTCH_archSub (&subarchdat, &orgarchdat, 2, vnumtab);
  if (o != 1) {
    SCOTCH_errorPrint ("main: SCOTCH_archSub returned %d on an internal error, 1 expected", o);
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
