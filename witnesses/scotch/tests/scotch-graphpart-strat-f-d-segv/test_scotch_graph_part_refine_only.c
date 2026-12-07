/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test partitions a graph with SCOTCH_graphPart() and a mapping
**  strategy given on the command line, which is meant to be made of a
**  refinement method only: nothing in it computes the partition that
**  the method refines. The library may refuse such a strategy, when it
**  parses it or when it runs it, or refine the partition that has all
**  the vertices in one part: the test checks that both routines return
**  and that, when they succeed, every vertex is in a part of the range.
**
**  Usage: test_scotch_graph_part_refine_only graph_file part_nbr strategy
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
  SCOTCH_Num          partnbr;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num *        parttab;
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 4) {
    SCOTCH_errorPrint ("usage: %s graph_file part_nbr strategy", argv[0]);
    exit (EXIT_FAILURE);
  }
  partnbr = (SCOTCH_Num) atol (argv[2]);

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
  SCOTCH_graphSize (&grafdat, &vertnbr, NULL);

  if ((parttab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < vertnbr; vertnum ++)
    parttab[vertnum] = -1;

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratGraphMap (&stradat, argv[3]) != 0)
    printf ("strategy refused when parsed\n");
  else if (SCOTCH_graphPart (&grafdat, partnbr, &stradat, parttab) != 0)
    printf ("strategy refused when run\n");
  else {
    for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
      if ((parttab[vertnum] < 0) || (parttab[vertnum] >= partnbr)) {
        SCOTCH_errorPrint ("main: vertex %ld is in part %ld, out of %ld parts",
                           (long) vertnum, (long) parttab[vertnum], (long) partnbr);
        exit (EXIT_FAILURE);
      }
    }
    printf ("graph partitioned\n");
  }

  free (parttab);
  SCOTCH_stratExit (&stradat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
