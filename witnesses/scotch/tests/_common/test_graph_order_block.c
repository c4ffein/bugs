/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test orders a graph with an ordering strategy that splits
**  column blocks (the blocking method "b"), and checks the column
**  blocks of the ordering that it gets: the ordering passes
**  SCOTCH_graphOrderCheck(), its column blocks cover all the vertices
**  and, when the minimum block weight of the strategy is given, no
**  column block weighs more than twice that weight plus one vertex,
**  the weight of a block being the sum of the loads of the vertices
**  that the inverse permutation places in it.
**
**  Usage: test_graph_order_block graph_file strategy [minimum_block_weight]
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
  SCOTCH_Ordering     ordedat;
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num *        velotab;
  SCOTCH_Num          velomax;
  SCOTCH_Num *        permtab;
  SCOTCH_Num *        peritab;
  SCOTCH_Num *        rangtab;
  SCOTCH_Num *        treetab;
  SCOTCH_Num          cblknbr;
  SCOTCH_Num          cblknum;
  SCOTCH_Num          cblkmin;
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 3) && (argc != 4)) {
    SCOTCH_errorPrint ("usage: %s graph_file strategy [minimum_block_weight]", argv[0]);
    exit (EXIT_FAILURE);
  }
  cblkmin = (argc == 4) ? (SCOTCH_Num) atol (argv[3]) : 0;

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
  SCOTCH_graphData (&grafdat, &baseval, &vertnbr, NULL, NULL, &velotab, NULL, NULL, NULL, NULL);

  if ((SCOTCH_stratInit (&stradat) != 0) ||
      (SCOTCH_stratGraphOrder (&stradat, argv[2]) != 0)) {
    SCOTCH_errorPrint ("main: cannot build ordering strategy");
    exit (EXIT_FAILURE);
  }

  if (((permtab = malloc (vertnbr       * sizeof (SCOTCH_Num))) == NULL) ||
      ((peritab = malloc (vertnbr       * sizeof (SCOTCH_Num))) == NULL) ||
      ((rangtab = malloc ((vertnbr + 1) * sizeof (SCOTCH_Num))) == NULL) ||
      ((treetab = malloc (vertnbr       * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  SCOTCH_randomReset ();
  if (SCOTCH_graphOrderInit (&grafdat, &ordedat, permtab, peritab, &cblknbr, rangtab, treetab) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize ordering");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphOrderCompute (&grafdat, &ordedat, &stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot order graph");
    exit (EXIT_FAILURE);
  }

  if ((cblknbr < 1) || (cblknbr > vertnbr) ||     /* Column blocks must cover all the vertices */
      (rangtab[0] != baseval)) {
    SCOTCH_errorPrint ("main: invalid column blocks");
    exit (EXIT_FAILURE);
  }
  if (rangtab[cblknbr] != (baseval + vertnbr)) {
    SCOTCH_errorPrint ("main: the %ld column blocks hold %ld vertices out of %ld",
                       (long) cblknbr, (long) (rangtab[cblknbr] - baseval), (long) vertnbr);
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphOrderCheck (&grafdat, &ordedat) != 0) {
    SCOTCH_errorPrint ("main: invalid ordering");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < vertnbr; vertnum ++) { /* The block weights below are read through peritab */
    if ((peritab[vertnum] < baseval) || (peritab[vertnum] >= (baseval + vertnbr)) ||
        (permtab[peritab[vertnum] - baseval] != (vertnum + baseval))) {
      SCOTCH_errorPrint ("main: invalid permutation");
      exit (EXIT_FAILURE);
    }
  }

  if (cblkmin > 0) {
    for (vertnum = 0, velomax = 1; vertnum < vertnbr; vertnum ++) {
      if ((velotab != NULL) && (velotab[vertnum] > velomax))
        velomax = velotab[vertnum];
    }
    for (cblknum = 0; cblknum < cblknbr; cblknum ++) {
      SCOTCH_Num          cblkwgt;
      SCOTCH_Num          ordenum;

      if (rangtab[cblknum + 1] <= rangtab[cblknum]) {
        SCOTCH_errorPrint ("main: invalid column block range");
        exit (EXIT_FAILURE);
      }
      for (ordenum = rangtab[cblknum], cblkwgt = 0; ordenum < rangtab[cblknum + 1]; ordenum ++)
        cblkwgt += (velotab != NULL) ? velotab[peritab[ordenum - baseval] - baseval] : 1;

      if (cblkwgt > (2 * cblkmin + velomax)) {    /* A block this heavy had to be split */
        SCOTCH_errorPrint ("main: column block %ld of %ld weighs %ld (minimum block weight %ld, heaviest vertex %ld)",
                           (long) cblknum, (long) cblknbr, (long) cblkwgt, (long) cblkmin, (long) velomax);
        exit (EXIT_FAILURE);
      }
    }
  }

  SCOTCH_graphOrderExit (&grafdat, &ordedat);
  SCOTCH_stratExit      (&stradat);
  SCOTCH_graphExit      (&grafdat);
  free (treetab);
  free (rangtab);
  free (peritab);
  free (permtab);

  exit (EXIT_SUCCESS);
}
