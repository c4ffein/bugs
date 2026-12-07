/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test colors a graph with SCOTCH_graphColor () and checks that
**  the coloring is valid: every vertex has one of the colors that the
**  routine says it used, and no edge links two vertices of the same
**  color.
**
**  Usage: test_graph_color_valid graph_file
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num *        verttab;
  SCOTCH_Num *        vendtab;
  SCOTCH_Num *        edgetab;
  SCOTCH_Num *        colotab;
  SCOTCH_Num          colonbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          conflnbr;                   /* Number of edges with ends of same color */
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphLoad (&grafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);
  SCOTCH_graphData (&grafdat, &baseval, &vertnbr, &verttab, &vendtab, NULL, NULL, NULL, &edgetab, NULL);

  if ((colotab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < vertnbr; vertnum ++)
    colotab[vertnum] = -1;
  colonbr = -1;

  SCOTCH_randomReset ();
  if (SCOTCH_graphColor (&grafdat, colotab, &colonbr, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot color graph");
    exit (EXIT_FAILURE);
  }

  for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
    if ((colotab[vertnum] < 0) || (colotab[vertnum] >= colonbr)) {
      SCOTCH_errorPrint ("main: vertex %ld has color %ld, out of the %ld colors used",
                         (long) (vertnum + baseval), (long) colotab[vertnum], (long) colonbr);
      exit (EXIT_FAILURE);
    }
  }

  conflnbr = 0;
  for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
    SCOTCH_Num          edgenum;

    for (edgenum = verttab[vertnum]; edgenum < vendtab[vertnum]; edgenum ++) {
      SCOTCH_Num          vertend;

      vertend = edgetab[edgenum - baseval] - baseval;
      if ((vertend > vertnum) && (colotab[vertend] == colotab[vertnum])) {
        if (conflnbr ++ == 0)
          SCOTCH_errorPrint ("main: vertices %ld and %ld are neighbors and both have color %ld",
                             (long) (vertnum + baseval), (long) (vertend + baseval), (long) colotab[vertnum]);
      }
    }
  }
  if (conflnbr != 0) {
    SCOTCH_errorPrint ("main: invalid coloring: %ld edges of the graph have their two ends of the same color",
                       (long) conflnbr);
    exit (EXIT_FAILURE);
  }

  free (colotab);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
