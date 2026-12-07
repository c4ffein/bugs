/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test bipartitions a graph without edges with the greedy graph
**  growing method run on four threads, sixteen passes per thread, in a
**  context that has its own random generator, and checks that every
**  vertex is given a part.
**
**  Every thread draws the vertices from which its parts grow from a
**  pseudo-random sequence: thread 0 from the generator of the context,
**  the others from generators of their own that are seeded from it.
**  No thread may read the generator of the context while thread 0
**  draws from it, else the sequences of the other threads, and the
**  bipartition, depend on the scheduling of the threads. This is for
**  ThreadSanitizer to check. The graph has no edges so that the gain
**  tables of the method, which the threads use next, stay empty, and
**  enough vertices for thread 0 to be still drawing when the other
**  threads start, however late they do.
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define VERTNBR                     20000
#define THRDNBR                     4
#define STRATSTRING                 "r{sep=h{pass=64}}"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Graph        bgrfdat;                    /* Graph bound to context */
  SCOTCH_Context      contdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num *        verttab;
  SCOTCH_Num *        velotab;
  SCOTCH_Num *        parttab;
  SCOTCH_Num          vertnum;

  SCOTCH_errorProg (argv[0]);

  if (argc != 1) {
    SCOTCH_errorPrint ("usage: %s", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (((verttab = (SCOTCH_Num *) malloc ((VERTNBR + 1) * sizeof (SCOTCH_Num))) == NULL) ||
      ((velotab = (SCOTCH_Num *) malloc (VERTNBR       * sizeof (SCOTCH_Num))) == NULL) ||
      ((parttab = (SCOTCH_Num *) malloc (VERTNBR       * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < VERTNBR; vertnum ++) {
    verttab[vertnum] = 0;                         /* No edges */
    velotab[vertnum] = 1 + 2 * (vertnum % 2);
    parttab[vertnum] = -1;
  }
  verttab[VERTNBR] = 0;

  SCOTCH_graphInit (&grafdat);
  if (SCOTCH_graphBuild (&grafdat, 0, VERTNBR, verttab, NULL, velotab, NULL, 0, NULL, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_contextInit (&contdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_contextRandomClone (&contdat) != 0) {
    SCOTCH_errorPrint ("main: cannot clone random context");
    exit (EXIT_FAILURE);
  }
  SCOTCH_contextRandomSeed (&contdat, 1);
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
  SCOTCH_graphExit   (&bgrfdat);                  /* Free the context graph before its bound context */
  SCOTCH_contextExit (&contdat);

  for (vertnum = 0; vertnum < VERTNBR; vertnum ++) {
    if ((parttab[vertnum] < 0) || (parttab[vertnum] > 1)) {
      SCOTCH_errorPrint ("main: invalid part number");
      exit (EXIT_FAILURE);
    }
  }

  SCOTCH_graphExit (&grafdat);
  free (parttab);
  free (velotab);
  free (verttab);

  exit (EXIT_SUCCESS);
}
