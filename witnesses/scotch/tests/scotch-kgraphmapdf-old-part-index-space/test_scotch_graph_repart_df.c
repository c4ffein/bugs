/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test repartitions a graph in three parts with the given mapping
**  strategy, three times, and checks that the three results are the same.
**
**  The graph is a 9 x 6 grid, the old partition of which is made of three
**  vertical strips, plus one isolated vertex, numbered first, of zero
**  load and zero migration cost.  Nothing can depend on the old part of
**  this vertex: it weighs nothing, is linked to nothing and costs nothing
**  to move.  The three runs only differ by this old part, 0, 1 or 2, that
**  is, by which of the old parts is met first in the old partition array.
**
**  The test is run on one thread, so that its result does not depend on
**  the number of cores.
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define GRIDWID                     9
#define GRIDHGT                     6
#define PARTNBR                     3
#define VERTNBR                     (GRIDWID * GRIDHGT + 1)

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Context      contdat;
  SCOTCH_Graph        grafdat;
  SCOTCH_Graph        cgrfdat;                    /* Graph bound to the context */
  SCOTCH_Strat        stradat;
  SCOTCH_Num          verttab[VERTNBR + 1];
  SCOTCH_Num          velotab[VERTNBR];
  SCOTCH_Num          vmlotab[VERTNBR];           /* Vertex migration costs     */
  SCOTCH_Num          edgetab[4 * VERTNBR];
  SCOTCH_Num          parotab[VERTNBR];           /* Old partition              */
  SCOTCH_Num          parttab[PARTNBR][VERTNBR];  /* New partition of each run  */
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenum;
  SCOTCH_Num          partnum;
  SCOTCH_Num          diffnbr;
  int                 x;
  int                 y;

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s mapping_strategy", argv[0]);
    exit (EXIT_FAILURE);
  }

  verttab[0] = 0;                                 /* Vertex 0 is isolated, weighs nothing and migrates for free */
  velotab[0] = 0;
  vmlotab[0] = 0;
  for (y = 0, vertnum = 1, edgenum = 0; y < GRIDHGT; y ++) {
    for (x = 0; x < GRIDWID; x ++, vertnum ++) {
      verttab[vertnum] = edgenum;
      velotab[vertnum] = 1;
      vmlotab[vertnum] = 1;
      parotab[vertnum] = (x * PARTNBR) / GRIDWID; /* Three vertical strips */
      if (y > 0)
        edgetab[edgenum ++] = vertnum - GRIDWID;
      if (x > 0)
        edgetab[edgenum ++] = vertnum - 1;
      if (x < (GRIDWID - 1))
        edgetab[edgenum ++] = vertnum + 1;
      if (y < (GRIDHGT - 1))
        edgetab[edgenum ++] = vertnum + GRIDWID;
    }
  }
  verttab[vertnum] = edgenum;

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

  if (SCOTCH_contextInit (&contdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_contextThreadSpawn (&contdat, 1, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot set threads of context");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphInit (&cgrfdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize context graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_contextBindGraph (&contdat, &grafdat, &cgrfdat) != 0) {
    SCOTCH_errorPrint ("main: cannot bind graph to context");
    exit (EXIT_FAILURE);
  }

  for (partnum = 0; partnum < PARTNBR; partnum ++) { /* For each old part of the isolated vertex */
    SCOTCH_Num          parttmp[VERTNBR];         /* SCOTCH_graphRepart() does not take a const old partition */

    parotab[0] = partnum;
    for (vertnum = 0; vertnum < VERTNBR; vertnum ++)
      parttmp[vertnum] = parotab[vertnum];

    SCOTCH_randomReset ();
    if (SCOTCH_stratInit (&stradat) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize strategy");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_stratGraphMap (&stradat, argv[1]) != 0) {
      SCOTCH_errorPrint ("main: cannot set strategy");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_graphRepart (&cgrfdat, PARTNBR, parttmp, 2.0, vmlotab, &stradat, parttab[partnum]) != 0) {
      SCOTCH_errorPrint ("main: cannot repartition graph");
      exit (EXIT_FAILURE);
    }
    SCOTCH_stratExit (&stradat);
  }

  SCOTCH_graphExit   (&cgrfdat);
  SCOTCH_contextExit (&contdat);
  SCOTCH_graphExit   (&grafdat);

  for (partnum = 1; partnum < PARTNBR; partnum ++) {
    for (vertnum = 1, diffnbr = 0; vertnum < VERTNBR; vertnum ++) { /* For all vertices of the grid */
      if (parttab[partnum][vertnum] != parttab[0][vertnum])
        diffnbr ++;
    }
    if (diffnbr != 0) {
      SCOTCH_errorPrint ("main: the repartition of the grid changes (%ld of %ld vertices) when the old part of the isolated vertex, of zero load and zero migration cost, is %ld instead of 0",
                         (long) diffnbr, (long) (VERTNBR - 1), (long) partnum);
      exit (EXIT_FAILURE);
    }
  }

  exit (EXIT_SUCCESS);
}
