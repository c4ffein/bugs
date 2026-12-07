/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test makes every memory allocation of SCOTCH_graphPartOvlView()
**  fail in turn, on the overlap partition of a path of six vertices,
**  and checks that the routine returns an error each time, and succeeds
**  when no allocation fails.
**
**  Usage: test_scotch_graph_part_ovl_view_alloc
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"
#include "../_common/fishim.h"

#define VERTNBR                     6
#define PARTNBR                     2

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Num          verttab[VERTNBR + 1];
  SCOTCH_Num          edgetab[2 * (VERTNBR - 1)];
  SCOTCH_Num          parttab[VERTNBR] = { 0, 0, -1, 1, 1, 1 }; /* Vertex 2 separates the two parts */
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenum;
  FILE *              fileptr;
  long                failnum;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 1) {
    SCOTCH_errorPrint ("usage: %s", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (fiLoaded () == 0) {
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    exit (77);
  }

  for (vertnum = 0, edgenum = 0; vertnum < VERTNBR; vertnum ++) { /* Build path graph */
    verttab[vertnum] = edgenum;
    if (vertnum > 0)
      edgetab[edgenum ++] = vertnum - 1;
    if (vertnum < (VERTNBR - 1))
      edgetab[edgenum ++] = vertnum + 1;
  }
  verttab[VERTNBR] = edgenum;

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, 0, VERTNBR, verttab, NULL, NULL, NULL, edgenum, edgetab, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen ("/dev/null", "w")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }

  for (failnum = 0; ; failnum ++) {
    fiArm (failnum);
    o = SCOTCH_graphPartOvlView (&grafdat, PARTNBR, parttab, fileptr);
    if (fiDisarm () == 0) {                       /* No allocation left to fail */
      if (o != 0) {
        SCOTCH_errorPrint ("main: cannot view overlap partition");
        exit (EXIT_FAILURE);
      }
      break;
    }
    if (o == 0) {
      SCOTCH_errorPrint ("main: failure of allocation %ld not reported", failnum);
      exit (EXIT_FAILURE);
    }
  }
  if (failnum < 1) {                              /* The work arrays, at least */
    SCOTCH_errorPrint ("main: no allocation was made to fail");
    exit (EXIT_FAILURE);
  }

  fclose (fileptr);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
