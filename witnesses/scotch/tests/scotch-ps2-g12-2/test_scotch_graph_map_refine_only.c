/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test maps a graph onto a complete graph with a mapping
**  strategy given on the command line, which is meant to be a
**  strategy made of refinement methods only: nothing in it computes
**  the mapping that they refine. SCOTCH_graphMap() may refuse such a
**  strategy, or refine the mapping of all vertices onto the whole of
**  the target: the test checks that it returns and that, when it
**  succeeds, every vertex is mapped onto a part of the target.
**
**  Usage: test_scotch_graph_map_refine_only graph_file part_nbr strategy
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

  if ((SCOTCH_archInit (&archdat) != 0) ||
      (SCOTCH_archCmplt (&archdat, partnbr) != 0)) {
    SCOTCH_errorPrint ("main: cannot create target architecture");
    exit (EXIT_FAILURE);
  }
  if ((SCOTCH_stratInit (&stradat) != 0) ||
      (SCOTCH_stratGraphMap (&stradat, argv[3]) != 0)) {
    SCOTCH_errorPrint ("main: cannot build mapping strategy");
    exit (EXIT_FAILURE);
  }

  if ((parttab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < vertnbr; vertnum ++)
    parttab[vertnum] = -1;

  if (SCOTCH_graphMap (&grafdat, &archdat, &stradat, parttab) == 0) {
    for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
      if ((parttab[vertnum] < 0) || (parttab[vertnum] >= partnbr)) {
        SCOTCH_errorPrint ("main: vertex %ld is mapped onto part %ld, out of %ld parts",
                           (long) vertnum, (long) parttab[vertnum], (long) partnbr);
        exit (EXIT_FAILURE);
      }
    }
  }
  else
    printf ("mapping strategy refused\n");

  free (parttab);
  SCOTCH_stratExit (&stradat);
  SCOTCH_archExit  (&archdat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
