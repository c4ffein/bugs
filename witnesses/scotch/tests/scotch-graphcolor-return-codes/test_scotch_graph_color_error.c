/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test colors a path of five vertices with SCOTCH_graphColor() and
**  prints the value that the routine returned.  Without argument, the
**  routine must succeed and the coloring must be valid.  With the argument
**  "fail", the caller states that the routine has been made to fail (one
**  of its allocations is refused by a preloaded malloc()): it must not
**  return the value it returns on success.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define VERTNBR                     5

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Num          verttab[VERTNBR + 1];
  SCOTCH_Num          edgetab[2 * (VERTNBR - 1)];
  SCOTCH_Num          colotab[VERTNBR];
  SCOTCH_Num          colonbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenum;
  int                 failflag;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc > 2) || ((argc == 2) && (strcmp (argv[1], "fail") != 0))) {
    SCOTCH_errorPrint ("usage: %s [fail]", argv[0]);
    exit (EXIT_FAILURE);
  }
  failflag = (argc == 2);

  for (vertnum = 0, edgenum = 0; vertnum < VERTNBR; vertnum ++) { /* Build a path */
    verttab[vertnum] = edgenum;
    if (vertnum > 0)
      edgetab[edgenum ++] = vertnum - 1;
    if (vertnum < (VERTNBR - 1))
      edgetab[edgenum ++] = vertnum + 1;
  }
  verttab[vertnum] = edgenum;

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, 0, VERTNBR, verttab, NULL, NULL, NULL, edgenum, edgetab, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }

  colonbr = 0;
  o = SCOTCH_graphColor (&grafdat, colotab, &colonbr, 0);

  SCOTCH_graphExit (&grafdat);

  printf ("SCOTCH_graphColor returned %d\n", o);

  if (failflag) {
    if (o == 0) {
      SCOTCH_errorPrint ("main: SCOTCH_graphColor returned 0 though it failed");
      exit (EXIT_FAILURE);
    }
  }
  else {
    if (o != 0) {
      SCOTCH_errorPrint ("main: cannot color graph");
      exit (EXIT_FAILURE);
    }
    for (vertnum = 0; vertnum < VERTNBR; vertnum ++) {
      if ((colotab[vertnum] < 0) || (colotab[vertnum] >= colonbr) ||
          ((vertnum > 0) && (colotab[vertnum] == colotab[vertnum - 1]))) {
        SCOTCH_errorPrint ("main: invalid coloring");
        exit (EXIT_FAILURE);
      }
    }
  }

  exit (EXIT_SUCCESS);
}
