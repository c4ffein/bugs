/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test orders a graph with the ordering strategy given on the
**  command line and checks that the result is an ordering: a
**  permutation of the vertices and its inverse. When a reference
**  strategy is given, it also checks that the ordering is the one that
**  the reference strategy yields, which is how a conditional strategy
**  is seen to take the branch it must take.
**
**  Usage: test_graph_order_strat graph_file strategy [reference_strategy]
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

/* This routine orders the graph with the given
** strategy and checks the permutation and the
** inverse permutation that it gets. The arrays
** are zeroed beforehand, so that an ordering
** that was not computed is not a permutation.
*/

static
void
graphOrder (
SCOTCH_Graph * const        grafptr,
const char * const          stratptr,
const SCOTCH_Num            baseval,
const SCOTCH_Num            vertnbr,
SCOTCH_Num * const          permtab,
SCOTCH_Num * const          peritab)
{
  SCOTCH_Strat        stradat;
  SCOTCH_Num          vertnum;

  if ((SCOTCH_stratInit (&stradat) != 0) ||
      (SCOTCH_stratGraphOrder (&stradat, stratptr) != 0)) {
    SCOTCH_errorPrint ("main: cannot build ordering strategy \"%s\"", stratptr);
    exit (EXIT_FAILURE);
  }

  memset (permtab, 0, vertnbr * sizeof (SCOTCH_Num));
  memset (peritab, 0, vertnbr * sizeof (SCOTCH_Num));
  SCOTCH_randomReset ();
  if (SCOTCH_graphOrder (grafptr, &stradat, permtab, peritab, NULL, NULL, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot order graph with strategy \"%s\"", stratptr);
    exit (EXIT_FAILURE);
  }
  SCOTCH_stratExit (&stradat);

  for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
    SCOTCH_Num          permval;

    permval = permtab[vertnum];
    if ((permval < baseval) || (permval >= (baseval + vertnbr)) ||
        (peritab[permval - baseval] != (vertnum + baseval))) {
      SCOTCH_errorPrint ("main: strategy \"%s\" does not yield a permutation (index of vertex %ld is %ld)",
                         stratptr, (long) (vertnum + baseval), (long) permval);
      exit (EXIT_FAILURE);
    }
  }
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num *        permtab;
  SCOTCH_Num *        peritab;
  SCOTCH_Num *        preftab;
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 3) && (argc != 4)) {
    SCOTCH_errorPrint ("usage: %s graph_file strategy [reference_strategy]", argv[0]);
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

  permtab = malloc (vertnbr * sizeof (SCOTCH_Num));
  peritab = malloc (vertnbr * sizeof (SCOTCH_Num));
  preftab = malloc (vertnbr * sizeof (SCOTCH_Num));
  if ((permtab == NULL) || (peritab == NULL) || (preftab == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  if (argc == 4) {                                /* Ordering of reference */
    graphOrder (&grafdat, argv[3], baseval, vertnbr, preftab, peritab);
  }
  graphOrder (&grafdat, argv[2], baseval, vertnbr, permtab, peritab);

  if (argc == 4) {
    for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
      if (permtab[vertnum] != preftab[vertnum]) {
        SCOTCH_errorPrint ("main: strategy \"%s\" does not yield the ordering of strategy \"%s\" (index of vertex %ld is %ld, not %ld)",
                           argv[2], argv[3], (long) (vertnum + baseval), (long) permtab[vertnum], (long) preftab[vertnum]);
        exit (EXIT_FAILURE);
      }
    }
  }

  free (preftab);
  free (peritab);
  free (permtab);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
