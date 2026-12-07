/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test partitions a graph several times with the same strategy
**  and the same random seed, in contexts of 1, 2, 4 and 8 threads that
**  have the deterministic option set, and checks that the partition
**  is the same for every number of threads.
**
**  Usage: test_graph_part_deterministic graph_file part_nbr strategy
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define THRDNBR                     4

static const int            thrdtab[THRDNBR] = { 1, 2, 4, 8 };

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        orggrafdat;                 /* Graph as loaded */
  SCOTCH_Strat        stradat;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          partnbr;
  SCOTCH_Num *        parttab;                    /* Partition of the current number of threads */
  SCOTCH_Num *        paretab;                    /* Partition computed with one thread         */
  int                 thrdnum;
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 4) {
    SCOTCH_errorPrint ("usage: %s graph_file part_nbr strategy", argv[0]);
    exit (EXIT_FAILURE);
  }
  partnbr = (SCOTCH_Num) atol (argv[2]);

  if (SCOTCH_graphInit (&orggrafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphLoad (&orggrafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);
  SCOTCH_graphSize (&orggrafdat, &vertnbr, NULL);

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratGraphMap (&stradat, argv[3]) != 0) {
    SCOTCH_errorPrint ("main: invalid strategy");
    exit (EXIT_FAILURE);
  }

  if (((parttab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) ||
      ((paretab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  for (thrdnum = 0; thrdnum < THRDNBR; thrdnum ++) {
    SCOTCH_Context      contdat;
    SCOTCH_Graph        grafdat;                  /* Graph bound to the context */

    if ((SCOTCH_contextInit         (&contdat)                                   != 0) ||
        (SCOTCH_contextOptionSetNum (&contdat, SCOTCH_OPTIONNUMDETERMINISTIC, 1) != 0) ||
        (SCOTCH_contextThreadSpawn  (&contdat, thrdtab[thrdnum], NULL)           != 0)) {
      SCOTCH_errorPrint ("main: cannot initialize context");
      exit (EXIT_FAILURE);
    }
    SCOTCH_contextRandomSeed  (&contdat, 1);
    SCOTCH_contextRandomReset (&contdat);
    if ((SCOTCH_graphInit        (&grafdat)                        != 0) ||
        (SCOTCH_contextBindGraph (&contdat, &orggrafdat, &grafdat) != 0)) {
      SCOTCH_errorPrint ("main: cannot bind graph to context");
      exit (EXIT_FAILURE);
    }

    if (SCOTCH_graphPart (&grafdat, partnbr, &stradat, parttab) != 0) {
      SCOTCH_errorPrint ("main: cannot partition graph");
      exit (EXIT_FAILURE);
    }

    if (thrdnum == 0)                             /* Keep partition of the one-thread run */
      memcpy (paretab, parttab, vertnbr * sizeof (SCOTCH_Num));
    else {
      for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
        if (parttab[vertnum] != paretab[vertnum]) {
          SCOTCH_errorPrint ("main: deterministic partition differs with %d threads: vertex %ld in part %ld, in part %ld with 1 thread",
                             thrdtab[thrdnum], (long) vertnum, (long) parttab[vertnum], (long) paretab[vertnum]);
          exit (EXIT_FAILURE);
        }
      }
    }

    SCOTCH_graphExit   (&grafdat);
    SCOTCH_contextExit (&contdat);
  }

  free (paretab);
  free (parttab);
  SCOTCH_stratExit (&stradat);
  SCOTCH_graphExit (&orggrafdat);

  exit (EXIT_SUCCESS);
}
