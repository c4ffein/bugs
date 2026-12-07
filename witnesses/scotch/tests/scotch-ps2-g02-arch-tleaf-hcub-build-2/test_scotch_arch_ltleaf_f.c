/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a labeled tree-leaf architecture through the Fortran
**  interface of the library, calling "scotchfarchltleaf" as a Fortran
**  compiler that appends an underscore to external names does, and
**  checks its size.
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

void                        scotchfarchltleaf_  (SCOTCH_Arch * const, const SCOTCH_Num * const, const SCOTCH_Num * const, const SCOTCH_Num * const, const SCOTCH_Num * const, const SCOTCH_Num * const, int * const);

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Arch         archdat;
  SCOTCH_Num          levlnbr    = 2;
  SCOTCH_Num          sizetab[2] = { 2, 4 };      /* Two subtrees of four leaves each */
  SCOTCH_Num          linktab[2] = { 3, 1 };
  SCOTCH_Num          permnbr    = 8;
  SCOTCH_Num          permtab[8] = { 0, 2, 4, 6, 1, 3, 5, 7 };
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  o = 1;
  scotchfarchltleaf_ (&archdat, &levlnbr, sizetab, linktab, &permnbr, permtab, &o);
  if (o != 0) {
    SCOTCH_errorPrint ("main: cannot build labeled tree-leaf architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archSize (&archdat) != 8) {
    SCOTCH_errorPrint ("main: invalid architecture size");
    exit (EXIT_FAILURE);
  }
  SCOTCH_archExit (&archdat);

  exit (EXIT_SUCCESS);
}
