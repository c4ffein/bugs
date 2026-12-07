/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test induces the graph of the two middle vertices of a path
**  of four vertices through the Fortran interface of
**  SCOTCH_graphInduceList() or SCOTCH_graphInducePart(),
**  "scotchfgraphinducelist" and "scotchfgraphinducepart", called as a
**  Fortran compiler that appends an underscore to external names
**  does: every argument is passed by reference, the number of vertices
**  and the part value included. The induced graph must be the edge
**  that links the two vertices.
**
**  usage: test_scotch_graph_induce_f list|part
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define VERTNBR                     4

void                        scotchfgraphinducelist_ (const SCOTCH_Graph * const, const SCOTCH_Num * const, const SCOTCH_Num * const, SCOTCH_Graph * const, int * const);
void                        scotchfgraphinducepart_ (const SCOTCH_Graph * const, const SCOTCH_Num * const, const SCOTCH_GraphPart2 * const, const SCOTCH_GraphPart2 * const, SCOTCH_Graph * const, int * const);

/*********************/
/*                   */
/* The main routine. */
/*                   */
/*********************/

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        orggrafdat;
  SCOTCH_Graph        indgrafdat;
  SCOTCH_Num          verttab[VERTNBR + 1];
  SCOTCH_Num          edgetab[VERTNBR * 2];
  SCOTCH_Num          vnumtab[VERTNBR];           /* List of kept vertices             */
  SCOTCH_GraphPart2   parttab[VERTNBR];           /* Part of every vertex              */
  SCOTCH_GraphPart2   partval;                    /* Part to keep                      */
  SCOTCH_Num          vnumnbr;                    /* Number of kept vertices           */
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenbr;
  SCOTCH_Num          indvertnbr;
  SCOTCH_Num          indedgenbr;
  int                 revaval;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 2) || ((strcmp (argv[1], "list") != 0) && (strcmp (argv[1], "part") != 0))) {
    SCOTCH_errorPrint ("usage: %s list|part", argv[0]);
    exit (EXIT_FAILURE);
  }

  for (vertnum = 0, edgenbr = 0; vertnum < VERTNBR; vertnum ++) { /* Build path graph */
    verttab[vertnum] = edgenbr;
    if (vertnum > 0)
      edgetab[edgenbr ++] = vertnum - 1;
    if (vertnum < (VERTNBR - 1))
      edgetab[edgenbr ++] = vertnum + 1;
    parttab[vertnum] = ((vertnum == 1) || (vertnum == 2)) ? 1 : 0;
  }
  verttab[VERTNBR] = edgenbr;
  vnumtab[0] = 1;
  vnumtab[1] = 2;
  vnumnbr    = 2;
  partval    = 1;

  if ((SCOTCH_graphInit (&orggrafdat) != 0) ||
      (SCOTCH_graphInit (&indgrafdat) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize graphs");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&orggrafdat, 0, VERTNBR, verttab, NULL, NULL, NULL, edgenbr, edgetab, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphCheck (&orggrafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid graph");
    exit (EXIT_FAILURE);
  }

  revaval = -1;
  if (strcmp (argv[1], "list") == 0)
    scotchfgraphinducelist_ (&orggrafdat, &vnumnbr, vnumtab, &indgrafdat, &revaval);
  else
    scotchfgraphinducepart_ (&orggrafdat, &vnumnbr, parttab, &partval, &indgrafdat, &revaval);
  if (revaval != 0) {
    SCOTCH_errorPrint ("main: scotchfgraphinduce%s fails for %d vertices out of %d", argv[1], (int) vnumnbr, VERTNBR);
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_graphCheck (&indgrafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid induced graph");
    exit (EXIT_FAILURE);
  }
  SCOTCH_graphSize (&indgrafdat, &indvertnbr, &indedgenbr);
  if ((indvertnbr != 2) || (indedgenbr != 2)) {
    SCOTCH_errorPrint ("main: induced graph has %d vertices and %d arcs, should have 2 and 2", (int) indvertnbr, (int) indedgenbr);
    exit (EXIT_FAILURE);
  }

  SCOTCH_graphExit (&indgrafdat);
  SCOTCH_graphExit (&orggrafdat);

  exit (EXIT_SUCCESS);
}
