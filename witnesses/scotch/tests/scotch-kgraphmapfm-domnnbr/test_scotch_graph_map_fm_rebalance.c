/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test maps a two-dimensional grid onto a complete graph with a
**  strategy that hands to the k-way Fiduccia-Mattheyses method a mapping
**  that has no frontier and is not balanced.  The method then computes
**  a mapping of its own, by recursive bipartitioning, which has more
**  parts than the one it was given, before refining it.
**
**  The mapping must succeed, and every vertex must be mapped onto a
**  vertex of the target architecture.
**
**  Usage: test_scotch_graph_map_fm_rebalance width height partnbr strategy
**         test_scotch_graph_map_fm_rebalance width height partnbr -b balrat
**    With "-b", the strategy is the one that SCOTCH_stratGraphMapBuild()
**    builds for SCOTCH_STRATBALANCE and the given imbalance ratio.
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
  SCOTCH_Arch         archdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num *        verttab;
  SCOTCH_Num *        edgetab;
  SCOTCH_Num *        parttab;
  SCOTCH_Num          widtnbr;
  SCOTCH_Num          heignbr;
  SCOTCH_Num          partnbr;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenbr;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 5) && ((argc != 6) || (strcmp (argv[4], "-b") != 0))) {
    SCOTCH_errorPrint ("usage: %s width height partnbr strategy | -b balrat", argv[0]);
    exit (EXIT_FAILURE);
  }
  widtnbr = (SCOTCH_Num) atol (argv[1]);
  heignbr = (SCOTCH_Num) atol (argv[2]);
  partnbr = (SCOTCH_Num) atol (argv[3]);
  if ((widtnbr < 1) || (heignbr < 1) || (partnbr < 1)) {
    SCOTCH_errorPrint ("main: invalid parameters");
    exit (EXIT_FAILURE);
  }
  vertnbr = widtnbr * heignbr;

  if (((verttab = malloc ((vertnbr + 1) * sizeof (SCOTCH_Num))) == NULL) ||
      ((edgetab = malloc (vertnbr * 4   * sizeof (SCOTCH_Num))) == NULL) ||
      ((parttab = malloc (vertnbr       * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0, edgenbr = 0; vertnum < vertnbr; vertnum ++) { /* Build grid */
    SCOTCH_Num          posxval;
    SCOTCH_Num          posyval;

    posxval = vertnum % widtnbr;
    posyval = vertnum / widtnbr;
    verttab[vertnum] = edgenbr;
    if (posxval > 0)
      edgetab[edgenbr ++] = vertnum - 1;
    if (posxval < (widtnbr - 1))
      edgetab[edgenbr ++] = vertnum + 1;
    if (posyval > 0)
      edgetab[edgenbr ++] = vertnum - widtnbr;
    if (posyval < (heignbr - 1))
      edgetab[edgenbr ++] = vertnum + widtnbr;
    parttab[vertnum] = -1;
  }
  verttab[vertnbr] = edgenbr;

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, 0, vertnbr, verttab, NULL, NULL, NULL, edgenbr, edgetab, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphCheck (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid graph");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archCmplt (&archdat, partnbr) != 0) {
    SCOTCH_errorPrint ("main: cannot build architecture");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (argc == 6) {
    if (SCOTCH_stratGraphMapBuild (&stradat, SCOTCH_STRATBALANCE, partnbr, atof (argv[5])) != 0) {
      SCOTCH_errorPrint ("main: cannot build strategy");
      exit (EXIT_FAILURE);
    }
  }
  else {
    if (SCOTCH_stratGraphMap (&stradat, argv[4]) != 0) {
      SCOTCH_errorPrint ("main: cannot set strategy");
      exit (EXIT_FAILURE);
    }
  }

  if (SCOTCH_graphMap (&grafdat, &archdat, &stradat, parttab) != 0) {
    SCOTCH_errorPrint ("main: cannot map graph");
    exit (EXIT_FAILURE);
  }

  for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
    if ((parttab[vertnum] < 0) || (parttab[vertnum] >= partnbr)) {
      SCOTCH_errorPrint ("main: vertex %ld is mapped onto %ld, which is not one of the %ld vertices of the target",
                         (long) vertnum, (long) parttab[vertnum], (long) partnbr);
      exit (EXIT_FAILURE);
    }
  }

  SCOTCH_stratExit (&stradat);
  SCOTCH_archExit  (&archdat);
  SCOTCH_graphExit (&grafdat);
  free (parttab);
  free (edgetab);
  free (verttab);

  exit (EXIT_SUCCESS);
}
