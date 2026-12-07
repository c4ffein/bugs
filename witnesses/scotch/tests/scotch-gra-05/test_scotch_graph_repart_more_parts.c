/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test partitions a graph into a first number of parts, then
**  repartitions it into a second number of parts, taking the first
**  partition as the old one, and checks that the new partition is
**  computed and that every vertex is given one of the new parts.
**
**  Usage: test_scotch_graph_repart_more_parts graph_file old_nparts nparts [strategy]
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
  SCOTCH_Strat        strodat;
  SCOTCH_Num          paronbr;
  SCOTCH_Num          partnbr;
  SCOTCH_Num *        parotab;
  SCOTCH_Num *        parttab;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if ((argc < 4) || (argc > 5)) {
    SCOTCH_errorPrint ("usage: %s graph_file old_nparts nparts [strategy]", argv[0]);
    exit (EXIT_FAILURE);
  }
  if (((paronbr = (SCOTCH_Num) atoi (argv[2])) < 1) ||
      ((partnbr = (SCOTCH_Num) atoi (argv[3])) < 1)) {
    SCOTCH_errorPrint ("main: invalid number of parts");
    exit (EXIT_FAILURE);
  }

  if ((SCOTCH_stratInit (&strodat) != 0) ||
      (SCOTCH_stratInit (&stradat) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize strategies");
    exit (EXIT_FAILURE);
  }
  if (argc == 5) {
    if (SCOTCH_stratGraphMap (&stradat, argv[4]) != 0) {
      SCOTCH_errorPrint ("main: invalid user-provided strategy");
      exit (EXIT_FAILURE);
    }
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

  SCOTCH_graphSize (&grafdat, &vertnbr, NULL);

  if (((parotab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) ||
      ((parttab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_graphPart (&grafdat, paronbr, &strodat, parotab) != 0) { /* Old partition, with default strategy */
    SCOTCH_errorPrint ("main: cannot compute old partition");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_graphRepart (&grafdat, partnbr, parotab, 0.1, NULL, &stradat, parttab) != 0) {
    SCOTCH_errorPrint ("main: cannot compute new partition");
    exit (EXIT_FAILURE);
  }

  for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
    if ((parttab[vertnum] < 0) || (parttab[vertnum] >= partnbr)) {
      SCOTCH_errorPrint ("main: invalid part number %ld for vertex %ld",
                         (long) parttab[vertnum], (long) vertnum);
      exit (EXIT_FAILURE);
    }
  }

  free (parttab);
  free (parotab);
  SCOTCH_stratExit (&stradat);
  SCOTCH_stratExit (&strodat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
