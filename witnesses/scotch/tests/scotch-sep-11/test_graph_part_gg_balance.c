/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test bipartitions a graph without edges, made of 30 vertices of
**  load 1 and 30 vertices of load 3, with the greedy graph growing
**  method run on 24 threads, one pass per thread, from four different
**  random seeds.
**
**  All the bipartitions of such a graph have the same, null, cut. What
**  a pass yields only depends on the random order in which it takes the
**  vertices: it moves them to the other part as long as this improves
**  the balance, and ends with two parts of load 60 half of the time,
**  and with a part 0 of load 59 or of load 61 a quarter of the time
**  each. Of the bipartitions of equal cut that its threads computed, the
**  method must keep the best balanced one: the test checks that both
**  parts have load 60, which only fails for another reason when none of
**  the 24 passes reached it (once in 2^24 seeds).
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define VERTNBR                     60
#define THRDNBR                     24
#define SEEDNBR                     4
#define STRATSTRING                 "r{sep=h{pass=1}}"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Graph        bgrfdat;                    /* Graph bound to context */
  SCOTCH_Context      contdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          verttab[VERTNBR + 1];
  SCOTCH_Num          velotab[VERTNBR];
  SCOTCH_Num          parttab[VERTNBR];
  SCOTCH_Num          loadtab[2];
  SCOTCH_Num          vertnum;
  SCOTCH_Num          seedval;

  SCOTCH_errorProg (argv[0]);

  if (argc != 1) {
    SCOTCH_errorPrint ("usage: %s", argv[0]);
    exit (EXIT_FAILURE);
  }

  for (vertnum = 0; vertnum < VERTNBR; vertnum ++) {
    verttab[vertnum] = 0;                         /* No edges */
    velotab[vertnum] = 1 + 2 * (vertnum % 2);
  }
  verttab[VERTNBR] = 0;

  SCOTCH_graphInit (&grafdat);
  if (SCOTCH_graphBuild (&grafdat, 0, VERTNBR, verttab, NULL, velotab, NULL, 0, NULL, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }

  for (seedval = 1; seedval <= SEEDNBR; seedval ++) {
    if (SCOTCH_contextInit (&contdat) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize context");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_contextRandomClone (&contdat) != 0) {
      SCOTCH_errorPrint ("main: cannot clone random context");
      exit (EXIT_FAILURE);
    }
    SCOTCH_contextRandomSeed (&contdat, seedval);
    if ((SCOTCH_contextOptionSetNum (&contdat, SCOTCH_OPTIONNUMDETERMINISTIC, 0) != 0) || /* So that all threads work */
        (SCOTCH_contextThreadSpawn  (&contdat, THRDNBR, NULL)                    != 0)) {
      SCOTCH_errorPrint ("main: cannot set context");
      exit (EXIT_FAILURE);
    }
    SCOTCH_graphInit (&bgrfdat);
    if (SCOTCH_contextBindGraph (&contdat, &grafdat, &bgrfdat) != 0) {
      SCOTCH_errorPrint ("main: cannot bind context");
      exit (EXIT_FAILURE);
    }

    SCOTCH_stratInit (&stradat);
    if (SCOTCH_stratGraphMap (&stradat, STRATSTRING) != 0) {
      SCOTCH_errorPrint ("main: cannot build strategy");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_graphPart (&bgrfdat, 2, &stradat, parttab) != 0) {
      SCOTCH_errorPrint ("main: cannot bipartition graph");
      exit (EXIT_FAILURE);
    }

    SCOTCH_stratExit   (&stradat);
    SCOTCH_graphExit   (&bgrfdat);                /* Free the context graph before its bound context */
    SCOTCH_contextExit (&contdat);

    loadtab[0] =
    loadtab[1] = 0;
    for (vertnum = 0; vertnum < VERTNBR; vertnum ++) {
      if ((parttab[vertnum] < 0) || (parttab[vertnum] > 1)) {
        SCOTCH_errorPrint ("main: invalid part number");
        exit (EXIT_FAILURE);
      }
      loadtab[parttab[vertnum]] += velotab[vertnum];
    }
    if (loadtab[0] != loadtab[1]) {
      SCOTCH_errorPrint ("main: seed %ld: parts of loads %ld and %ld kept, out of %d bipartitions of null cut",
                         (long) seedval, (long) loadtab[0], (long) loadtab[1], THRDNBR);
      exit (EXIT_FAILURE);
    }
  }

  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
