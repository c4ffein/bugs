/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test computes an ordering of a graph with both a direct and an
**  inverse permutation array, and checks what SCOTCH_graphOrderCheck()
**  says of it, as it is and once the direct permutation array no
**  longer is the inverse of the inverse permutation array.
**
**  Usage: test_scotch_graph_order_check graph_file valid|swapped|range
**    valid   : the ordering as it was computed: it must pass
**    swapped : the ranks of the first two vertices are exchanged in the
**              direct permutation array: it must not pass
**    range   : the rank of one vertex is set to a value that is no rank
**              (one less than the base value): it must not pass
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
  SCOTCH_Ordering     ordedat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num *        permtab;
  SCOTCH_Num *        peritab;
  SCOTCH_Num          permtmp;
  FILE *              fileptr;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 3) ||
      ((strcmp (argv[2], "valid") != 0) && (strcmp (argv[2], "swapped") != 0) && (strcmp (argv[2], "range") != 0))) {
    SCOTCH_errorPrint ("usage: %s graph_file valid|swapped|range", argv[0]);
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
  if (vertnbr < 3) {
    SCOTCH_errorPrint ("main: graph is too small");
    exit (EXIT_FAILURE);
  }

  if (((permtab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) ||
      ((peritab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_stratInit (&stradat) != 0) {         /* Default ordering strategy */
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphOrderInit (&grafdat, &ordedat, permtab, peritab, NULL, NULL, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize ordering");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphOrderCompute (&grafdat, &ordedat, &stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot order graph");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < vertnbr; vertnum ++) { /* What a valid pair of arrays is */
    if ((permtab[vertnum] < baseval) || (permtab[vertnum] >= (baseval + vertnbr)) ||
        (peritab[permtab[vertnum] - baseval] != (vertnum + baseval))) {
      SCOTCH_errorPrint ("main: invalid ordering computed");
      exit (EXIT_FAILURE);
    }
  }

  if (strcmp (argv[2], "swapped") == 0) {         /* Still a permutation, no longer the inverse of peritab */
    permtmp    = permtab[0];
    permtab[0] = permtab[1];
    permtab[1] = permtmp;
  }
  else if (strcmp (argv[2], "range") == 0)        /* No longer a permutation */
    permtab[2] = baseval - 1;

  o = SCOTCH_graphOrderCheck (&grafdat, &ordedat);

  if (strcmp (argv[2], "valid") == 0) {
    if (o != 0) {
      SCOTCH_errorPrint ("main: valid ordering not accepted");
      exit (EXIT_FAILURE);
    }
  }
  else if (o == 0) {
    SCOTCH_errorPrint ("main: ordering accepted, the direct permutation of which is not the inverse of its inverse permutation");
    exit (EXIT_FAILURE);
  }

  SCOTCH_graphOrderExit (&grafdat, &ordedat);
  SCOTCH_stratExit      (&stradat);
  SCOTCH_graphExit      (&grafdat);
  free (peritab);
  free (permtab);

  exit (EXIT_SUCCESS);
}
