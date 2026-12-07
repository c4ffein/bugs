/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a graph with the testGraphBuild() routine that the
**  internal graphDump() routine wrote, and checks that it is the graph
**  of the file that was dumped.  The code of testGraphBuild() is pasted
**  after this file before it is compiled.
**
**  Usage: test_graph_dump_built graph_file
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/graph.h"
#include "scotch.h"

void                        testGraphBuild (Graph *);

int
main (
int                 argc,
char *              argv[])
{
  Graph               grafdat;                    /* Graph built by the generated code */
  SCOTCH_Graph        filedat;                    /* Graph that was dumped             */
  const Graph *       fileptr;
  FILE *              strmptr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  testGraphBuild (&grafdat);
  if (graphCheck (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid built graph");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_graphInit (&filedat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if ((strmptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphLoad (&filedat, strmptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  fclose (strmptr);
  fileptr = (const Graph *) &filedat;

  if ((grafdat.baseval != fileptr->baseval) ||
      (grafdat.vertnbr != fileptr->vertnbr) ||
      (grafdat.edgenbr != fileptr->edgenbr) ||
      (grafdat.velosum != fileptr->velosum) ||
      (grafdat.edlosum != fileptr->edlosum) ||
      (memcmp (grafdat.edgetax + grafdat.baseval, fileptr->edgetax + fileptr->baseval, grafdat.edgenbr * sizeof (Gnum)) != 0)) {
    SCOTCH_errorPrint ("main: built graph differs from dumped graph");
    exit (EXIT_FAILURE);
  }
  if ((grafdat.edlotax == NULL) != (fileptr->edlotax == NULL)) {
    SCOTCH_errorPrint ("main: built graph and dumped graph do not both have edge loads");
    exit (EXIT_FAILURE);
  }
  if ((grafdat.edlotax != NULL) &&
      (memcmp (grafdat.edlotax + grafdat.baseval, fileptr->edlotax + fileptr->baseval, grafdat.edgenbr * sizeof (Gnum)) != 0)) {
    SCOTCH_errorPrint ("main: edge loads of built graph differ from those of dumped graph");
    exit (EXIT_FAILURE);
  }

  SCOTCH_graphExit (&filedat);                    /* Arrays of built graph are static */

  exit (EXIT_SUCCESS);
}

/* The testGraphBuild() code will be pasted after this line */

