/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test orders a graph with an ordering strategy one method of
**  which fails when it is run, and checks that SCOTCH_graphOrder()
**  returns an error, after which everything can be freed.  What the
**  failed ordering frees without having set it, or does not free at
**  all, is for the sanitizers to catch.
**
**  The method that fails is the blocking method with a minimum block
**  size of 0, "b{cmin=0,strat=s}": the strategy parser accepts it and
**  hgraphOrderBl() refuses it.
**
**  Usage: test_graph_order_fail graph_file strategy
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
  SCOTCH_Graph        grafdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num *        permtab;
  SCOTCH_Num *        peritab;
  FILE *              fileptr;
  int                 o;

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
  SCOTCH_graphSize (&grafdat, &vertnbr, NULL);

  if ((SCOTCH_stratInit (&stradat) != 0) ||
      (SCOTCH_stratGraphOrder (&stradat, argv[2]) != 0)) {
    SCOTCH_errorPrint ("main: cannot build ordering strategy");
    exit (EXIT_FAILURE);
  }

  if (((permtab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) ||
      ((peritab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  o = SCOTCH_graphOrder (&grafdat, &stradat, permtab, peritab, NULL, NULL, NULL);

  SCOTCH_stratExit (&stradat);
  SCOTCH_graphExit (&grafdat);
  free (peritab);
  free (permtab);

  if (o == 0) {
    SCOTCH_errorPrint ("main: ordering computed by a strategy that cannot be run");
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
