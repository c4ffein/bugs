/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test gives an empty strategy string to SCOTCH_stratGraphMap()
**  or to SCOTCH_stratGraphOrder(). A strategy is made of one method at
**  least: either the empty string is refused, or it stands for no
**  choice of the user, that is, for the default strategy.
**
**  When the string is accepted, the test partitions or orders the
**  graph with the strategy. Either the computation fails, which is
**  another way of refusing the strategy, or its result is the one of a
**  strategy that was only initialized. Both computations are made on
**  one thread, from the same state of the pseudo-random generator.
**
**  Usage: test_strat_empty map|order graph_file
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define PARTNBR                     4

/* This routine partitions or orders the graph
** with the strategy of the given string, or
** with the default strategy if there is none.
** It returns:
** - 0   : if the result has been computed.
** - 1   : if the strategy string is refused, or
**         if the computation fails with it.
** It exits on error.
*/

static
int
graphCompute (
SCOTCH_Context * const      contptr,
SCOTCH_Graph * const        grafptr,
const int                   ordeval,              /* Order if set, else partition      */
const char * const          stratptr,             /* Strategy string, NULL for default */
const SCOTCH_Num            vertnbr,
SCOTCH_Num * const          resutab)              /* Part array, or permutation        */
{
  SCOTCH_Strat        stradat;
  int                 o;

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (stratptr != NULL) {                         /* An error message is expected if the string is refused */
    o = (ordeval != 0)
        ? SCOTCH_stratGraphOrder (&stradat, stratptr)
        : SCOTCH_stratGraphMap   (&stradat, stratptr);
    if (o != 0) {
      SCOTCH_stratExit (&stradat);
      return (1);
    }
  }

  memset (resutab, ~0, vertnbr * sizeof (SCOTCH_Num));
  SCOTCH_contextRandomReset (contptr);
  o = (ordeval != 0)
      ? SCOTCH_graphOrder (grafptr, &stradat, resutab, NULL, NULL, NULL, NULL)
      : SCOTCH_graphPart  (grafptr, PARTNBR, &stradat, resutab);
  SCOTCH_stratExit (&stradat);
  if ((o != 0) && (stratptr == NULL)) {
    SCOTCH_errorPrint ("main: cannot compute %s with default strategy", (ordeval != 0) ? "ordering" : "partition");
    exit (EXIT_FAILURE);
  }

  return ((o != 0) ? 1 : 0);
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Context      contdat;
  SCOTCH_Graph        orggrafdat;                 /* Graph as loaded          */
  SCOTCH_Graph        grafdat;                    /* Graph bound to a context */
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num *        dflttab;                    /* Result of the default strategy */
  SCOTCH_Num *        resutab;                    /* Result of the empty strategy   */
  FILE *              fileptr;
  int                 ordeval;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 3) ||
      ((strcmp (argv[1], "map") != 0) && (strcmp (argv[1], "order") != 0))) {
    SCOTCH_errorPrint ("usage: %s map|order graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }
  ordeval = (strcmp (argv[1], "order") == 0);

  if (SCOTCH_graphInit (&orggrafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[2], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphLoad (&orggrafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);
  SCOTCH_graphData (&orggrafdat, &baseval, &vertnbr, NULL, NULL, NULL, NULL, NULL, NULL, NULL);

  if ((SCOTCH_contextInit        (&contdat)          != 0) || /* One thread: the same computation twice gives the same result */
      (SCOTCH_contextThreadSpawn (&contdat, 1, NULL) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }
  if ((SCOTCH_graphInit        (&grafdat)                        != 0) ||
      (SCOTCH_contextBindGraph (&contdat, &orggrafdat, &grafdat) != 0)) {
    SCOTCH_errorPrint ("main: cannot bind graph to context");
    exit (EXIT_FAILURE);
  }

  if (((dflttab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) ||
      ((resutab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  graphCompute (&contdat, &grafdat, ordeval, NULL, vertnbr, dflttab);
  if (graphCompute (&contdat, &grafdat, ordeval, "", vertnbr, resutab) == 0) { /* If empty string accepted */
    for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
      if (resutab[vertnum] != dflttab[vertnum]) {
        SCOTCH_errorPrint ((ordeval != 0)
                           ? "main: empty ordering strategy accepted, but it gives vertex %ld index %ld, not index %ld of the default strategy"
                           : "main: empty mapping strategy accepted, but it puts vertex %ld in part %ld, not in part %ld of the default strategy",
                           (long) (vertnum + baseval), (long) resutab[vertnum], (long) dflttab[vertnum]);
        exit (EXIT_FAILURE);
      }
    }
  }

  free (resutab);
  free (dflttab);
  SCOTCH_graphExit   (&grafdat);
  SCOTCH_graphExit   (&orggrafdat);
  SCOTCH_contextExit (&contdat);

  exit (EXIT_SUCCESS);
}
