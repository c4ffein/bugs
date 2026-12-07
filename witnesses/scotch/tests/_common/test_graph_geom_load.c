/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads a valid graph file in one of the foreign formats the
**  library reads, and checks that the graph it yields is consistent and
**  has the base value and the numbers of vertices and of arcs that the
**  file describes.
**
**  Usage: test_graph_geom_load format graph_file data base vertnbr edgenbr
**    format  : chaco, habo or mmkt
**    data    : the parameter string of the loader, "" for none (habo: the
**              number of the matrix in the file; mmkt: the base value of
**              the indices of the file)
**    base    : expected base value of the graph
**    vertnbr : expected number of vertices
**    edgenbr : expected number of arcs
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
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          edgenbr;
  FILE *              fileptr;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 7) {
    SCOTCH_errorPrint ("usage: %s format graph_file data base vertnbr edgenbr", argv[0]);
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[2], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }

  if (strcmp (argv[1], "chaco") == 0)
    o = SCOTCH_graphGeomLoadChac (&grafdat, NULL, fileptr, NULL, argv[3]);
  else if (strcmp (argv[1], "habo") == 0)
    o = SCOTCH_graphGeomLoadHabo (&grafdat, NULL, fileptr, NULL, argv[3]);
  else if (strcmp (argv[1], "mmkt") == 0)
    o = SCOTCH_graphGeomLoadMmkt (&grafdat, NULL, fileptr, NULL, argv[3]);
  else {
    SCOTCH_errorPrint ("main: unknown format");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  if (o != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphCheck (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: loaded graph is not consistent");
    exit (EXIT_FAILURE);
  }

  SCOTCH_graphData (&grafdat, &baseval, &vertnbr, NULL, NULL, NULL, NULL, &edgenbr, NULL, NULL);
  if ((baseval != (SCOTCH_Num) atol (argv[4])) ||
      (vertnbr != (SCOTCH_Num) atol (argv[5])) ||
      (edgenbr != (SCOTCH_Num) atol (argv[6]))) {
    SCOTCH_errorPrint ("main: loaded graph has base %ld, %ld vertices and %ld arcs, not %s, %s and %s",
                       (long) baseval, (long) vertnbr, (long) edgenbr, argv[4], argv[5], argv[6]);
    exit (EXIT_FAILURE);
  }

  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
