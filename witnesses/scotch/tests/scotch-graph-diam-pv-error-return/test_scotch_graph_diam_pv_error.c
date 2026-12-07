/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks the return value of SCOTCH_graphDiamPV() on a path
**  of five vertices: the vertex-traversal pseudo-diameter, 4, when the
**  routine succeeds and, as its interface says ("< 0 : on error"), a
**  negative value when it fails.  With the argument "fail", the caller
**  states that the routine has been made to fail (the allocation of its
**  context is refused by a preloaded malloc()), and a negative value is
**  required.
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
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenum;
  SCOTCH_Num          diamval;
  int                 failflag;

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
  if (SCOTCH_graphCheck (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid graph");
    exit (EXIT_FAILURE);
  }

  diamval = SCOTCH_graphDiamPV (&grafdat);

  SCOTCH_graphExit (&grafdat);

  if (failflag) {
    if (diamval >= 0) {
      SCOTCH_errorPrint ("main: SCOTCH_graphDiamPV returned %ld on error, which reads as a diameter: errors are negative", (long) diamval);
      exit (EXIT_FAILURE);
    }
  }
  else if (diamval != (VERTNBR - 1)) {
    SCOTCH_errorPrint ("main: invalid pseudo-diameter (%ld instead of %ld)", (long) diamval, (long) (VERTNBR - 1));
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
