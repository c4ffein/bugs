/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test asks SCOTCH_archSub() for the sub-architecture made of the
**  first terminal of a one-level tree-leaf architecture that has as many
**  terminals as a SCOTCH_Num can count. The routine may build it, or
**  fail for want of memory: the test checks that what it returns is
**  consistent. What it computes on the way, the size of an array of one
**  more slot than there are terminals, is for the sanitizers to check.
*/

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Arch         orgarchdat;
  SCOTCH_Arch         subarchdat;
  SCOTCH_Num          sizeval;
  SCOTCH_Num          linkval;
  SCOTCH_Num          vnumval;

  SCOTCH_errorProg (argv[0]);

  if ((SCOTCH_archInit (&orgarchdat) != 0) ||
      (SCOTCH_archInit (&subarchdat) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize architectures");
    exit (EXIT_FAILURE);
  }

  sizeval = SCOTCH_NUMMAX;
  linkval = 1;
  if (SCOTCH_archTleaf (&orgarchdat, 1, &sizeval, &linkval) != 0) /* If library no longer wants such an architecture */
    exit (EXIT_SUCCESS);                          /* Nothing to restrict                                          */
  if (SCOTCH_archSize (&orgarchdat) != SCOTCH_NUMMAX) {
    SCOTCH_errorPrint ("main: invalid tree-leaf architecture size");
    exit (EXIT_FAILURE);
  }

  vnumval = 0;
  if (SCOTCH_archSub (&subarchdat, &orgarchdat, 1, &vnumval) == 0) {
    if (SCOTCH_archSize (&subarchdat) != 1) {
      SCOTCH_errorPrint ("main: invalid sub-architecture size");
      exit (EXIT_FAILURE);
    }
    SCOTCH_archExit (&subarchdat);
  }
  SCOTCH_archExit (&orgarchdat);

  exit (EXIT_SUCCESS);
}
