/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This program loads a graph and writes it as C source code with the
**  internal graphDump() routine, under the name testGraphBuild().  The
**  code is then compiled and run with test_graph_dump_built.c, as
**  check_scotch_graph_dump does for SCOTCH_graphDump().
**
**  Usage: test_graph_dump graph_file code_file
*/

#include <stdio.h>
#include <stdlib.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/graph.h"
#include "../libscotch/graph_dump.h"
#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s graph_file code_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file (1)");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphLoad (&grafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  if ((fileptr = fopen (argv[2], "w")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file (2)");
    exit (EXIT_FAILURE);
  }
  if (graphDump ((Graph *) &grafdat, "test", "", fileptr) != 0) { /* Routine will be testGraphBuild() */
    SCOTCH_errorPrint ("main: cannot dump graph");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
