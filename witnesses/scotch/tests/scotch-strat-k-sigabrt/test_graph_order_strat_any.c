/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test orders a graph with the ordering strategy given on the
**  command line, which the library may not be able to run as it is
**  written. The library may refuse it, when it parses it or when it
**  runs it, or order the graph with it: the test checks that both
**  routines return and that, when they succeed, the result is an
**  ordering: a permutation of the vertices and its inverse. What a
**  method reads or writes out of its arrays is for the sanitizers, or
**  for the system, to catch.
**
**  Usage: test_graph_order_strat_any graph_file strategy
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
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num *        permtab;
  SCOTCH_Num *        peritab;
  FILE *              fileptr;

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

  permtab = malloc (vertnbr * sizeof (SCOTCH_Num));
  peritab = malloc (vertnbr * sizeof (SCOTCH_Num));
  if ((permtab == NULL) || (peritab == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  memset (permtab, ~0, vertnbr * sizeof (SCOTCH_Num)); /* An ordering that is not computed is not a permutation */
  memset (peritab, ~0, vertnbr * sizeof (SCOTCH_Num));

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratGraphOrder (&stradat, argv[2]) != 0)
    printf ("strategy refused when parsed\n");
  else if (SCOTCH_graphOrder (&grafdat, &stradat, permtab, peritab, NULL, NULL, NULL) != 0)
    printf ("strategy refused when run\n");
  else {
    for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
      SCOTCH_Num          permval;

      permval = permtab[vertnum];
      if ((permval < baseval) || (permval >= (baseval + vertnbr)) ||
          (peritab[permval - baseval] != (vertnum + baseval))) {
        SCOTCH_errorPrint ("main: strategy \"%s\" does not yield a permutation (index of vertex %ld is %ld)",
                           argv[2], (long) (vertnum + baseval), (long) permval);
        exit (EXIT_FAILURE);
      }
    }
    printf ("graph ordered\n");
  }

  free (peritab);
  free (permtab);
  SCOTCH_stratExit (&stradat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
