/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a path graph of four vertices three times: without
**  edge loads, with edge loads all equal to one, and with edge loads 2, 5
**  and 3. It checks the edge load sum and average that SCOTCH_graphStat()
**  returns: the first two graphs are the same graph and must have the
**  same sum, 3, and the sum of the third is 10, each edge being counted
**  once.
**
**  Usage: test_scotch_graph_stat_edlo
*/

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define VERTNBR                     4
#define EDGENBR                     6             /* Number of arcs */

static
void
graphStatEdlo (
const char * const          nameptr,              /* Name of the graph, for messages */
SCOTCH_Num * const          edlotab,              /* Edge load array, or NULL        */
const SCOTCH_Num            edlosumref,           /* Expected sum of edge loads      */
const double                edloavgref)           /* Expected average edge load      */
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Num          verttab[VERTNBR + 1] = { 0, 1, 3, 5, 6 };
  SCOTCH_Num          edgetab[EDGENBR]     = { 1, 0, 2, 1, 3, 2 };
  SCOTCH_Num          edlosum;
  double              edloavg;

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, 0, VERTNBR, verttab, NULL, NULL, NULL, EDGENBR, edgetab, edlotab) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphCheck (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid graph");
    exit (EXIT_FAILURE);
  }

  SCOTCH_graphStat (&grafdat, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
                    NULL, NULL, &edlosum, &edloavg, NULL);

  if (edlosum != edlosumref) {
    SCOTCH_errorPrint ("main: invalid edge load sum %s (%ld, should be %ld)", nameptr, (long) edlosum, (long) edlosumref);
    exit (EXIT_FAILURE);
  }
  if (fabs (edloavg - edloavgref) > 1e-9) {
    SCOTCH_errorPrint ("main: invalid average edge load %s (%f, should be %f)", nameptr, edloavg, edloavgref);
    exit (EXIT_FAILURE);
  }

  SCOTCH_graphExit (&grafdat);
}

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
  SCOTCH_Num          edloonetab[EDGENBR] = { 1, 1, 1, 1, 1, 1 };
  SCOTCH_Num          edlowgttab[EDGENBR]  = { 2, 2, 5, 5, 3, 3 }; /* Edges (0,1), (1,2), (2,3) */

  SCOTCH_errorProg (argv[0]);

  if (argc != 1) {
    SCOTCH_errorPrint ("usage: %s", argv[0]);
    exit (EXIT_FAILURE);
  }

  graphStatEdlo ("without edge loads",    NULL,       3,  1.0);
  graphStatEdlo ("with unit edge loads",  edloonetab, 3,  1.0);
  graphStatEdlo ("with edge loads 2 5 3", edlowgttab, 10, 10.0 / 3.0);

  exit (EXIT_SUCCESS);
}
