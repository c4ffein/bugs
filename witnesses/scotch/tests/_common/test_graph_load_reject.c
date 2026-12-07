/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads a graph file that is not valid, in the Scotch format
**  or in one of the foreign formats the library reads, and checks that
**  the loader rejects it, after which the graph can still be freed.  The
**  memory errors and the integer overflows of a loader that trusts what
**  it reads are for the sanitizers to catch.
**
**  Usage: test_graph_load_reject format invalid_graph_file [base]
**    format : scotch, chaco, habo or mmkt
**    base   : for scotch, the base value asked of SCOTCH_graphLoad()
**             (-1 by default: the base of the file)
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
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          edgenbr;
  FILE *              fileptr;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 3) && (argc != 4)) {
    SCOTCH_errorPrint ("usage: %s format invalid_graph_file [base]", argv[0]);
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

  if (strcmp (argv[1], "scotch") == 0)
    o = SCOTCH_graphLoad (&grafdat, fileptr, (argc == 4) ? (SCOTCH_Num) atol (argv[3]) : -1, 0);
  else if (strcmp (argv[1], "chaco") == 0)
    o = SCOTCH_graphGeomLoadChac (&grafdat, NULL, fileptr, NULL, NULL);
  else if (strcmp (argv[1], "habo") == 0)
    o = SCOTCH_graphGeomLoadHabo (&grafdat, NULL, fileptr, NULL, NULL);
  else if (strcmp (argv[1], "mmkt") == 0)
    o = SCOTCH_graphGeomLoadMmkt (&grafdat, NULL, fileptr, NULL, NULL);
  else {
    SCOTCH_errorPrint ("main: unknown format");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  if (o == 0) {
    SCOTCH_graphSize  (&grafdat, &vertnbr, &edgenbr);
    SCOTCH_errorPrint ("main: invalid graph accepted (%ld vertices, %ld arcs)", (long) vertnbr, (long) edgenbr);
    exit (EXIT_FAILURE);
  }

  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
