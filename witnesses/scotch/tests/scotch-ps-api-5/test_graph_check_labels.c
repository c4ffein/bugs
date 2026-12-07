/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a path of four vertices with vertex labels and checks
**  that SCOTCH_graphCheck() accepts labels that are all distinct and
**  rejects a label given to two vertices, as SCOTCH_graphLoad() does of a
**  graph file.
**
**  Usage: test_graph_check_labels unique|duplicate
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define VERTNBR                     4
#define EDGENBR                     6

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  int                 duplflag;
  int                 o;

  static SCOTCH_Num   verttab[VERTNBR + 1] = { 0, 1, 3, 5, 6 };
  static SCOTCH_Num   edgetab[EDGENBR]     = { 1, 0, 2, 1, 3, 2 };
  static SCOTCH_Num   vlbltab[2][VERTNBR]  = { { 10, 11, 12, 13 },    /* Distinct labels                 */
                                               { 10, 10, 11, 12 } };  /* Label 10 given to two vertices  */

  SCOTCH_errorProg (argv[0]);

  if ((argc != 2) ||
      ((strcmp (argv[1], "unique") != 0) && (strcmp (argv[1], "duplicate") != 0))) {
    SCOTCH_errorPrint ("usage: %s unique|duplicate", argv[0]);
    exit (EXIT_FAILURE);
  }
  duplflag = (strcmp (argv[1], "duplicate") == 0) ? 1 : 0;

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, 0, VERTNBR, verttab, NULL, NULL, vlbltab[duplflag], EDGENBR, edgetab, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }

  o = SCOTCH_graphCheck (&grafdat);
  if ((duplflag == 0) && (o != 0)) {
    SCOTCH_errorPrint ("main: graph with distinct vertex labels rejected");
    exit (EXIT_FAILURE);
  }
  if ((duplflag != 0) && (o == 0)) {
    SCOTCH_errorPrint ("main: graph with a duplicate vertex label accepted");
    exit (EXIT_FAILURE);
  }

  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
