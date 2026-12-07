/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test orders a graph with the given ordering strategy and
**  checks that the ordering is computed and is a valid permutation.
**  It is meant for graphs with vertex loads and isolated vertices,
**  ordered by the minimum degree methods ("d", "f").
**
**  Usage: test_graph_order_isolated graph_file strategy
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  FILE *              fileptr;
  SCOTCH_Graph        grafdat;
  SCOTCH_Ordering     ordedat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num *        permtab;
  SCOTCH_Num *        peritab;

  SCOTCH_errorProg (argv[0]);

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s graph_file strategy", argv[0]);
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

  SCOTCH_graphData (&grafdat, &baseval, &vertnbr, NULL, NULL, NULL, NULL, NULL, NULL, NULL);

  if (((permtab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) ||
      ((peritab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratGraphOrder (&stradat, argv[2]) != 0) {
    SCOTCH_errorPrint ("main: invalid ordering strategy");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_graphOrderInit (&grafdat, &ordedat, permtab, peritab, NULL, NULL, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize ordering");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphOrderCompute (&grafdat, &ordedat, &stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot order graph with strategy \"%s\"", argv[2]);
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphOrderCheck (&grafdat, &ordedat) != 0) {
    SCOTCH_errorPrint ("main: invalid ordering");
    exit (EXIT_FAILURE);
  }

  for (vertnum = 0; vertnum < vertnbr; vertnum ++) { /* Permutations must be inverse of each other */
    SCOTCH_Num          permval;

    permval = permtab[vertnum];
    if ((permval < baseval) || (permval >= (vertnbr + baseval)) ||
        (peritab[permval - baseval] != (vertnum + baseval))) {
      SCOTCH_errorPrint ("main: invalid permutation");
      exit (EXIT_FAILURE);
    }
  }

  SCOTCH_graphOrderExit (&grafdat, &ordedat);
  SCOTCH_stratExit      (&stradat);
  SCOTCH_graphExit      (&grafdat);
  free (peritab);
  free (permtab);

  exit (EXIT_SUCCESS);
}
