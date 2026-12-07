/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a labeled tree-leaf architecture with
**  SCOTCH_archLtleaf(), with no other declaration of the routine than
**  the one of "scotch.h", and checks its size.
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Arch         archdat;
  SCOTCH_Num          sizetab[2] = { 2, 4 };      /* Two subtrees of four leaves each */
  SCOTCH_Num          linktab[2] = { 3, 1 };
  SCOTCH_Num          permtab[8] = { 0, 2, 4, 6, 1, 3, 5, 7 };

  SCOTCH_errorProg (argv[0]);

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archLtleaf (&archdat, 2, sizetab, linktab, 8, permtab) != 0) {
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
