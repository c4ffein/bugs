/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test bipartitions a graph by recursive bipartitioning with the
**  bipartitioning strategy "hz": a greedy graph growing ("h") followed by
**  the "z" method, which moves all the vertices to the first part.  Once
**  all the vertices of the graph are in the first part, they are all
**  mapped onto the same part, whatever "h" did before.
**
**  The graph has one isolated vertex and a path of VERTNBR - 1 vertices.
**  Its vertex loads are either all 1 ("unit"), or 2 for the isolated
**  vertex and 0 for the vertices of the path ("zero"): in the latter case
**  "h" keeps the loaded vertex in the first part and moves vertices of
**  zero load to the second one, which changes the size of the first part
**  but not its load.  The test is run for several random seeds, since the
**  result of "h" depends on its first, random, seed vertex.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define VERTNBR                     9
#define SEEDNBR                     8

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          verttab[VERTNBR + 1];
  SCOTCH_Num          velotab[VERTNBR];
  SCOTCH_Num          edgetab[2 * (VERTNBR - 2)];
  SCOTCH_Num          parttab[VERTNBR];
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenum;
  SCOTCH_Num          seedval;
  int                 zeroflag;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 2) || ((strcmp (argv[1], "unit") != 0) && (strcmp (argv[1], "zero") != 0))) {
    SCOTCH_errorPrint ("usage: %s unit|zero", argv[0]);
    exit (EXIT_FAILURE);
  }
  zeroflag = (strcmp (argv[1], "zero") == 0);

  verttab[0] =                                    /* Vertex 0 is isolated */
  verttab[1] = 0;
  velotab[0] = (zeroflag != 0) ? 2 : 1;
  for (vertnum = 1, edgenum = 0; vertnum < VERTNBR; vertnum ++) { /* The other vertices make a path */
    velotab[vertnum] = (zeroflag != 0) ? 0 : 1;
    if (vertnum > 1)
      edgetab[edgenum ++] = vertnum - 1;
    if (vertnum < (VERTNBR - 1))
      edgetab[edgenum ++] = vertnum + 1;
    verttab[vertnum + 1] = edgenum;
  }

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, 0, VERTNBR, verttab, NULL, velotab, NULL, edgenum, edgetab, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphCheck (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid graph");
    exit (EXIT_FAILURE);
  }

  for (seedval = 1; seedval <= SEEDNBR; seedval ++) {
    SCOTCH_randomSeed  (seedval);
    SCOTCH_randomReset ();

    if (SCOTCH_stratInit (&stradat) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize strategy");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_stratGraphMap (&stradat, "r{sep=hz}") != 0) {
      SCOTCH_errorPrint ("main: cannot set strategy");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_graphPart (&grafdat, 2, &stradat, parttab) != 0) {
      SCOTCH_errorPrint ("main: cannot partition graph");
      exit (EXIT_FAILURE);
    }
    SCOTCH_stratExit (&stradat);

    for (vertnum = 1; vertnum < VERTNBR; vertnum ++) {
      if (parttab[vertnum] != parttab[0]) {
        SCOTCH_errorPrint ("main: vertex %ld is in part %ld and vertex 0 in part %ld after \"z\" moved all vertices to the first part (seed %ld)",
                           (long) vertnum, (long) parttab[vertnum], (long) parttab[0], (long) seedval);
        exit (EXIT_FAILURE);
      }
    }
  }

  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
