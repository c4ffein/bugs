/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test maps a graph of three vertices of loads 10, 1 and 1, with
**  no edge, onto two parts, by a recursive bipartitioning followed by
**  a k-way Fiduccia-Mattheyses refinement of tight balance. The
**  mapping that the refinement receives is unbalanced and has no
**  frontier: this is where the refinement builds a mapping strategy
**  of its own to start again from. The test checks that every vertex
**  is mapped; run with LeakSanitizer, it also checks that all that
**  the library allocated was freed.
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define VERTNBR                     3
#define PARTNBR                     2

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          verttab[VERTNBR + 1] = { 0, 0, 0, 0 };
  SCOTCH_Num          velotab[VERTNBR]     = { 10, 1, 1 };
  SCOTCH_Num          edgetab[1]           = { 0 };
  SCOTCH_Num          parttab[VERTNBR];
  SCOTCH_Num          vertnum;

  SCOTCH_errorProg (argv[0]);

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, 0, VERTNBR, verttab, NULL, velotab, NULL, 0, edgetab, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if ((SCOTCH_archInit (&archdat) != 0) ||
      (SCOTCH_archCmplt (&archdat, PARTNBR) != 0)) {
    SCOTCH_errorPrint ("main: cannot create target architecture");
    exit (EXIT_FAILURE);
  }
  if ((SCOTCH_stratInit (&stradat) != 0) ||
      (SCOTCH_stratGraphMap (&stradat, "r{sep=h{pass=10}}f{bal=0.01}") != 0)) {
    SCOTCH_errorPrint ("main: cannot build mapping strategy");
    exit (EXIT_FAILURE);
  }

  for (vertnum = 0; vertnum < VERTNBR; vertnum ++)
    parttab[vertnum] = -1;
  if (SCOTCH_graphMap (&grafdat, &archdat, &stradat, parttab) != 0) {
    SCOTCH_errorPrint ("main: cannot compute mapping");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < VERTNBR; vertnum ++) {
    if ((parttab[vertnum] < 0) || (parttab[vertnum] >= PARTNBR)) {
      SCOTCH_errorPrint ("main: vertex %ld is mapped onto part %ld", (long) vertnum, (long) parttab[vertnum]);
      exit (EXIT_FAILURE);
    }
  }

  SCOTCH_stratExit (&stradat);
  SCOTCH_archExit  (&archdat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
