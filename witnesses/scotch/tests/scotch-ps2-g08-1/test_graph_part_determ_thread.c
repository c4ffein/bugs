/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test bipartitions a graph with the greedy graph growing method,
**  in contexts that have the deterministic option set, the same random
**  seed and one, two, three and four threads. It checks that the
**  bipartition does not depend on the number of threads, which is what
**  the deterministic option is documented to ensure.
**
**  Usage: test_graph_part_determ_thread graph_file
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define THRDMAX                     4
#define STRATSTRING                 "r{sep=h{pass=4}}"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Graph        bgrfdat;                    /* Graph bound to context */
  SCOTCH_Context      contdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          diffnbr;
  SCOTCH_Num *        parttab;                    /* Part array for each number of threads */
  SCOTCH_Num *        partptr;
  FILE *              fileptr;
  int                 thrdnbr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  SCOTCH_graphInit (&grafdat);
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphLoad (&grafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);
  SCOTCH_graphSize (&grafdat, &vertnbr, NULL);

  if ((parttab = (SCOTCH_Num *) malloc (THRDMAX * vertnbr * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  for (thrdnbr = 1; thrdnbr <= THRDMAX; thrdnbr ++) {
    partptr = parttab + ((thrdnbr - 1) * vertnbr);

    if (SCOTCH_contextInit (&contdat) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize context");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_contextRandomClone (&contdat) != 0) { /* Same random sequence for all contexts */
      SCOTCH_errorPrint ("main: cannot clone random context");
      exit (EXIT_FAILURE);
    }
    SCOTCH_contextRandomSeed (&contdat, 1);
    if ((SCOTCH_contextOptionSetNum (&contdat, SCOTCH_OPTIONNUMDETERMINISTIC, 1) != 0) ||
        (SCOTCH_contextThreadSpawn  (&contdat, thrdnbr, NULL)                    != 0)) {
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
    if (SCOTCH_graphPart (&bgrfdat, 2, &stradat, partptr) != 0) {
      SCOTCH_errorPrint ("main: cannot bipartition graph");
      exit (EXIT_FAILURE);
    }

    SCOTCH_stratExit   (&stradat);
    SCOTCH_graphExit   (&bgrfdat);                /* Free the context graph before its bound context */
    SCOTCH_contextExit (&contdat);

    for (vertnum = 0, diffnbr = 0; vertnum < vertnbr; vertnum ++) {
      if (partptr[vertnum] != parttab[vertnum])
        diffnbr ++;
    }
    if (diffnbr != 0) {
      SCOTCH_errorPrint ("main: with %d threads, %ld vertices out of %ld are not in the part they are in with one thread",
                         thrdnbr, (long) diffnbr, (long) vertnbr);
      exit (EXIT_FAILURE);
    }
  }

  free             (parttab);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
