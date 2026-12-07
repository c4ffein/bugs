/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test parses a strategy string in which a method is not given
**  all of its strategy parameters, and checks that the strategy can
**  be used as any other: it is saved by SCOTCH_stratSave() and, when
**  a graph is given, the graph is bipartitioned with it.
**
**  Usage: test_strat_param_unset map|dmap|dorder strategy_string [graph_file]
**    map    : the string is given to SCOTCH_stratGraphMap()
**    dmap   : the string is given to SCOTCH_stratDgraphMap()
**    dorder : the string is given to SCOTCH_stratDgraphOrder()
**    graph_file : centralized graph to bipartition, for "map" only
**
**  No routine of the MPI library is called.
*/

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mpi.h>

#include "ptscotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Strat        stradat;
  SCOTCH_Graph        grafdat;
  FILE *              fileptr;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num *        parttab;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (((argc != 3) && (argc != 4)) ||
      ((strcmp (argv[1], "map") != 0) && (strcmp (argv[1], "dmap") != 0) && (strcmp (argv[1], "dorder") != 0)) ||
      ((argc == 4) && (strcmp (argv[1], "map") != 0))) {
    SCOTCH_errorPrint ("usage: %s map|dmap|dorder strategy_string [graph_file]", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (strcmp (argv[1], "map") == 0)
    o = SCOTCH_stratGraphMap (&stradat, argv[2]);
  else if (strcmp (argv[1], "dmap") == 0)
    o = SCOTCH_stratDgraphMap (&stradat, argv[2]);
  else
    o = SCOTCH_stratDgraphOrder (&stradat, argv[2]);
  if (o != 0) {
    SCOTCH_errorPrint ("main: cannot parse strategy \"%s\"", argv[2]);
    exit (EXIT_FAILURE);
  }

  if (argc == 4) {                                /* If strategy has to be applied */
    if (SCOTCH_graphInit (&grafdat) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize graph");
      exit (EXIT_FAILURE);
    }
    if ((fileptr = fopen (argv[3], "r")) == NULL) {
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
    if (SCOTCH_graphPart (&grafdat, 2, &stradat, parttab) != 0) {
      SCOTCH_errorPrint ("main: cannot partition graph with strategy \"%s\"", argv[2]);
      exit (EXIT_FAILURE);
    }
    free (parttab);
    SCOTCH_graphExit (&grafdat);
  }

  if ((fileptr = tmpfile ()) == NULL) {
    SCOTCH_errorPrint ("main: cannot open temporary file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratSave (&stradat, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot save strategy \"%s\"", argv[2]);
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  SCOTCH_stratExit (&stradat);

  exit (EXIT_SUCCESS);
}
