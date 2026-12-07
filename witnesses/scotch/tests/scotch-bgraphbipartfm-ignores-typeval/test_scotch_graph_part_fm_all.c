/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test bipartitions a small graph of irregular vertex loads with
**  the given mapping strategy, and checks that the two parts have the
**  same load.
**
**  The graph has three isolated vertices of load 1 (0, 1, 2) and a path
**  of three vertices of loads 1, 4 and 6 (3, 4, 5).  The Gibbs-Poole-
**  Stockmeyer method ("g") yields parts of loads 5 and 9: {3, 4} and
**  {0, 1, 2, 5}.  Neither of the two frontier vertices, 4 and 5, can
**  move without worsening the imbalance; moving two of the isolated
**  vertices, which do not belong to the frontier, yields the exact
**  balance, 7 and 7, at no cost.  This is what a method that considers
**  all the vertices does: the exactifier ("x"), and the Fiduccia-
**  Mattheyses method when it is asked to ("f{type=a}").
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define VERTNBR                     6
#define EDGENBR                     4

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          parttab[VERTNBR];
  SCOTCH_Num          loadtab[2];
  SCOTCH_Num          vertnum;

  static const SCOTCH_Num verttab[VERTNBR + 1] = { 0, 0, 0, 0, 1, 3, 4 };
  static const SCOTCH_Num edgetab[EDGENBR]     = { 4, 3, 5, 4 };
  static const SCOTCH_Num velotab[VERTNBR]     = { 1, 1, 1, 1, 4, 6 };

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s mapping_strategy", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, 0, VERTNBR, verttab, NULL, velotab, NULL, EDGENBR, edgetab, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphCheck (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid graph");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratGraphMap (&stradat, argv[1]) != 0) {
    SCOTCH_errorPrint ("main: cannot set strategy");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_graphPart (&grafdat, 2, &stradat, parttab) != 0) {
    SCOTCH_errorPrint ("main: cannot partition graph");
    exit (EXIT_FAILURE);
  }

  loadtab[0] =
  loadtab[1] = 0;
  for (vertnum = 0; vertnum < VERTNBR; vertnum ++) {
    if ((parttab[vertnum] < 0) || (parttab[vertnum] > 1)) {
      SCOTCH_errorPrint ("main: invalid part");
      exit (EXIT_FAILURE);
    }
    loadtab[parttab[vertnum]] += velotab[vertnum];
  }

  SCOTCH_stratExit (&stradat);
  SCOTCH_graphExit (&grafdat);

  if (loadtab[0] != loadtab[1]) {
    SCOTCH_errorPrint ("main: parts have loads %ld and %ld, not 7 and 7 as moving two isolated vertices of load 1 would give",
                       (long) loadtab[0], (long) loadtab[1]);
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
