/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test computes a partition with overlap of a graph and checks
**  that the partition is computed, that every part number is either
**  that of a part or -1, and that every vertex belongs to at least one
**  part: a separator vertex, of part number -1, belongs to the parts
**  of its neighbors, so at least one of them must be in a part.
**
**  Usage: test_scotch_graph_part_ovl_cover nparts graph_file [strategy]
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
  SCOTCH_Strat        stradat;
  SCOTCH_Num          baseval;
  SCOTCH_Num          partnbr;
  SCOTCH_Num *        parttab;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num *        verttab;
  SCOTCH_Num *        vendtab;
  SCOTCH_Num *        edgetab;
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if ((argc < 3) || (argc > 4)) {
    SCOTCH_errorPrint ("usage: %s nparts graph_file [strategy]", argv[0]);
    exit (EXIT_FAILURE);
  }

  if ((partnbr = (SCOTCH_Num) atoi (argv[1])) < 1) {
    SCOTCH_errorPrint ("main: invalid number of parts (\"%s\")", argv[1]);
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (argc == 4) {
    if (SCOTCH_stratGraphPartOvl (&stradat, argv[3]) != 0) {
      SCOTCH_errorPrint ("main: invalid user-provided strategy");
      exit (EXIT_FAILURE);
    }
  }

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[2], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphLoad (&grafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  SCOTCH_graphData (&grafdat, &baseval, &vertnbr, &verttab, &vendtab, NULL, NULL, NULL, &edgetab, NULL);

  if ((parttab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_graphPartOvl (&grafdat, partnbr, &stradat, parttab) != 0) {
    SCOTCH_errorPrint ("main: cannot compute partition");
    exit (EXIT_FAILURE);
  }

  for (vertnum = 0; vertnum < vertnbr; vertnum ++) { /* Un-based traversal */
    SCOTCH_Num          edgenum;

    if ((parttab[vertnum] < -1) || (parttab[vertnum] >= partnbr)) {
      SCOTCH_errorPrint ("main: invalid part number %ld for vertex %ld",
                         (long) parttab[vertnum], (long) (vertnum + baseval));
      exit (EXIT_FAILURE);
    }
    if (parttab[vertnum] >= 0)                    /* If vertex belongs to one part only */
      continue;

    for (edgenum = verttab[vertnum]; edgenum < vendtab[vertnum]; edgenum ++) {
      if (parttab[edgetab[edgenum - baseval] - baseval] >= 0) /* If separator vertex belongs to the part of a neighbor */
        break;
    }
    if (edgenum >= vendtab[vertnum]) {
      SCOTCH_errorPrint ("main: vertex %ld belongs to no part", (long) (vertnum + baseval));
      exit (EXIT_FAILURE);
    }
  }

  free (parttab);
  SCOTCH_stratExit (&stradat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
