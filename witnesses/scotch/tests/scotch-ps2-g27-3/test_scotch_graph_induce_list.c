/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test asks SCOTCH_graphInduceList() for the subgraph that a list
**  of vertices induces in a graph.
**
**  Usage: test_scotch_graph_induce_list accept|reject graph_file vertnum...
**    accept : the list is valid: the routine must succeed, and the
**             induced graph be a consistent graph of as many vertices as
**             the list holds
**    reject : one of the vertex numbers is not a vertex number of the
**             graph: the routine must return an error. The induced graph
**             is then freed, as a caller that frees all that it
**             initialized does
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define LISTSIZ                     64

int
main (
int                 argc,
char *              argv[])
{
  FILE *              fileptr;
  SCOTCH_Graph        orggrafdat;
  SCOTCH_Graph        indgrafdat;
  SCOTCH_Num          indlisttab[LISTSIZ];
  SCOTCH_Num          indlistnbr;
  SCOTCH_Num          indvertnbr;
  int                 rejeval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc < 4) || (argc > (3 + LISTSIZ)) ||
      ((strcmp (argv[1], "accept") != 0) && (strcmp (argv[1], "reject") != 0))) {
    SCOTCH_errorPrint ("usage: %s accept|reject graph_file vertnum...", argv[0]);
    exit (EXIT_FAILURE);
  }
  rejeval = (strcmp (argv[1], "reject") == 0);

  for (indlistnbr = 0; indlistnbr < (argc - 3); indlistnbr ++)
    indlisttab[indlistnbr] = (SCOTCH_Num) atol (argv[indlistnbr + 3]);

  if (SCOTCH_graphInit (&orggrafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph (1)");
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

  if (SCOTCH_graphInit (&indgrafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph (2)");
    exit (EXIT_FAILURE);
  }

  o = SCOTCH_graphInduceList (&orggrafdat, indlistnbr, indlisttab, &indgrafdat);

  if (rejeval != 0) {
    if (o == 0) {
      SCOTCH_errorPrint ("main: invalid vertex list accepted");
      exit (EXIT_FAILURE);
    }
  }
  else {
    if (o != 0) {
      SCOTCH_errorPrint ("main: cannot induce graph");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_graphCheck (&indgrafdat) != 0) {
      SCOTCH_errorPrint ("main: invalid induced graph");
      exit (EXIT_FAILURE);
    }
    SCOTCH_graphSize (&indgrafdat, &indvertnbr, NULL);
    if (indvertnbr != indlistnbr) {
      SCOTCH_errorPrint ("main: invalid induced graph size");
      exit (EXIT_FAILURE);
    }
  }

  SCOTCH_graphExit (&indgrafdat);
  SCOTCH_graphExit (&orggrafdat);

  exit (EXIT_SUCCESS);
}
