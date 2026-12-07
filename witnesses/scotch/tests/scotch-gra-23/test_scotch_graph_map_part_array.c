/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test maps a graph onto a complete graph of four vertices,
**  either from an old mapping (SCOTCH_graphRemap) or with one fixed
**  vertex (SCOTCH_graphMapFixed), one terminal number of the old or
**  fixed part array being given on the command line. It checks that
**  the mapping is computed when this terminal exists, and that an
**  error is returned when it does not. Run with LeakSanitizer, it also
**  checks that the routines leave nothing allocated.
**
**  The graph is a 4x4 grid, plus one vertex without neighbors.
**
**  Usage: test_scotch_graph_map_part_array old|fixed terminal
**    old   : vertex 7 of the grid was on the given terminal
**    fixed : the vertex without neighbors is fixed to the given terminal
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define GRIDDIM                     4
#define VERTNBR                     (GRIDDIM * GRIDDIM + 1)
#define PARTNBR                     4

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          verttab[VERTNBR + 1];
  SCOTCH_Num          edgetab[4 * VERTNBR];
  SCOTCH_Num          parotab[VERTNBR];
  SCOTCH_Num          parttab[VERTNBR];
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenum;
  SCOTCH_Num          termnum;
  int                 fixdval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 3) ||
      ((strcmp (argv[1], "old") != 0) && (strcmp (argv[1], "fixed") != 0))) {
    SCOTCH_errorPrint ("usage: %s old|fixed terminal", argv[0]);
    exit (EXIT_FAILURE);
  }
  fixdval = (strcmp (argv[1], "fixed") == 0);
  termnum = (SCOTCH_Num) atol (argv[2]);

  for (vertnum = 0, edgenum = 0; vertnum < VERTNBR; vertnum ++) {
    verttab[vertnum] = edgenum;
    parotab[vertnum] = vertnum % PARTNBR;
    parttab[vertnum] = -1;
    if (vertnum < (GRIDDIM * GRIDDIM)) {          /* If vertex belongs to the grid */
      if ((vertnum % GRIDDIM) > 0)
        edgetab[edgenum ++] = vertnum - 1;
      if ((vertnum % GRIDDIM) < (GRIDDIM - 1))
        edgetab[edgenum ++] = vertnum + 1;
      if ((vertnum / GRIDDIM) > 0)
        edgetab[edgenum ++] = vertnum - GRIDDIM;
      if ((vertnum / GRIDDIM) < (GRIDDIM - 1))
        edgetab[edgenum ++] = vertnum + GRIDDIM;
    }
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
  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archCmplt (&archdat, PARTNBR) != 0) {
    SCOTCH_errorPrint ("main: cannot create architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }

  if (fixdval != 0) {
    parttab[VERTNBR - 1] = termnum;
    o = SCOTCH_graphMapFixed (&grafdat, &archdat, &stradat, parttab);
  }
  else {
    parotab[7] = termnum;
    o = SCOTCH_graphRemap (&grafdat, &archdat, parotab, 0.1, NULL, &stradat, parttab);
  }

  if ((termnum >= 0) && (termnum < PARTNBR)) {    /* If terminal exists */
    if (o != 0) {
      SCOTCH_errorPrint ("main: cannot compute mapping");
      exit (EXIT_FAILURE);
    }
    for (vertnum = 0; vertnum < VERTNBR; vertnum ++) {
      if ((parttab[vertnum] < 0) || (parttab[vertnum] >= PARTNBR)) {
        SCOTCH_errorPrint ("main: invalid terminal %ld for vertex %ld",
                           (long) parttab[vertnum], (long) vertnum);
        exit (EXIT_FAILURE);
      }
    }
    if ((fixdval != 0) && (parttab[VERTNBR - 1] != termnum)) {
      SCOTCH_errorPrint ("main: fixed vertex moved to terminal %ld", (long) parttab[VERTNBR - 1]);
      exit (EXIT_FAILURE);
    }
  }
  else if (o == 0) {
    SCOTCH_errorPrint ("main: terminal %ld of the %s part array accepted, target has %ld",
                       (long) termnum, argv[1], (long) PARTNBR);
    exit (EXIT_FAILURE);
  }

  SCOTCH_stratExit (&stradat);
  SCOTCH_archExit  (&archdat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
