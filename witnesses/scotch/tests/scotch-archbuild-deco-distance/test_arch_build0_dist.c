/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a decomposition-defined architecture from a target
**  graph with SCOTCH_archBuild0(), all the vertices of the graph being
**  terminals, and checks the distances of the architecture: between any
**  two terminals, the distance must be the length of the shortest path
**  between their two vertices in the graph, the length of an edge being
**  its load.
**
**  Usage: test_arch_build0_dist graph_file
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
  SCOTCH_Arch         archdat;
  SCOTCH_Strat        stradat;
  SCOTCH_ArchDom      domndat[2];
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num *        verttab;
  SCOTCH_Num *        vendtab;
  SCOTCH_Num *        edgetab;
  SCOTCH_Num *        edlotab;
  SCOTCH_Num *        disttab;                    /* Shortest paths, as computed here */
  SCOTCH_Num          vertnum;
  SCOTCH_Num          vertend;
  SCOTCH_Num          vertmid;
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
  SCOTCH_graphData (&grafdat, &baseval, &vertnbr, &verttab, &vendtab, NULL, NULL, NULL, &edgetab, &edlotab);

  if ((disttab = malloc (vertnbr * vertnbr * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < vertnbr; vertnum ++) { /* Length of the edges; -1 for no path yet */
    SCOTCH_Num          edgenum;

    for (vertend = 0; vertend < vertnbr; vertend ++)
      disttab[vertnum * vertnbr + vertend] = (vertend == vertnum) ? 0 : -1;
    for (edgenum = verttab[vertnum]; edgenum < vendtab[vertnum]; edgenum ++) {
      SCOTCH_Num          edloval;

      vertend = edgetab[edgenum - baseval] - baseval;
      edloval = (edlotab != NULL) ? edlotab[edgenum - baseval] : 1;
      if ((disttab[vertnum * vertnbr + vertend] < 0) ||
          (disttab[vertnum * vertnbr + vertend] > edloval))
        disttab[vertnum * vertnbr + vertend] = edloval;
    }
  }
  for (vertmid = 0; vertmid < vertnbr; vertmid ++) { /* Shortest paths through each vertex in turn */
    for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
      for (vertend = 0; vertend < vertnbr; vertend ++) {
        SCOTCH_Num          distval;

        if ((disttab[vertnum * vertnbr + vertmid] < 0) ||
            (disttab[vertmid * vertnbr + vertend] < 0))
          continue;
        distval = disttab[vertnum * vertnbr + vertmid] + disttab[vertmid * vertnbr + vertend];
        if ((disttab[vertnum * vertnbr + vertend] < 0) ||
            (disttab[vertnum * vertnbr + vertend] > distval))
          disttab[vertnum * vertnbr + vertend] = distval;
      }
    }
  }

  if ((SCOTCH_archInit  (&archdat) != 0) ||
      (SCOTCH_stratInit (&stradat) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archBuild0 (&archdat, &grafdat, 0, NULL, &stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot build architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archSize (&archdat) != vertnbr) {
    SCOTCH_errorPrint ("main: invalid architecture size");
    exit (EXIT_FAILURE);
  }

  for (vertnum = 0; vertnum < vertnbr; vertnum ++) { /* The terminal of a vertex bears its number */
    for (vertend = 0; vertend < vertnbr; vertend ++) {
      SCOTCH_Num          distval;

      if ((SCOTCH_archDomTerm (&archdat, &domndat[0], vertnum + baseval) != 0) ||
          (SCOTCH_archDomTerm (&archdat, &domndat[1], vertend + baseval) != 0)) {
        SCOTCH_errorPrint ("main: cannot get terminal domains");
        exit (EXIT_FAILURE);
      }
      distval = SCOTCH_archDomDist (&archdat, &domndat[0], &domndat[1]);
      if (distval != disttab[vertnum * vertnbr + vertend]) {
        SCOTCH_errorPrint ("main: distance between terminals %ld and %ld is %ld, shortest path is %ld",
                           (long) (vertnum + baseval), (long) (vertend + baseval),
                           (long) distval, (long) disttab[vertnum * vertnbr + vertend]);
        exit (EXIT_FAILURE);
      }
    }
  }

  free (disttab);
  SCOTCH_stratExit (&stradat);
  SCOTCH_archExit  (&archdat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
