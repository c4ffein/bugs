/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This program partitions a graph into eight parts, with one thread
**  and the default strategy, in a context of its own, and writes the
**  part of every vertex to its standard output. Before that, it may
**  set one of the two context options that make the pseudo-random
**  seed, hence the partition, the same at every launch.
**
**  It does not check anything by itself: check_context_fixed_seed.sh
**  runs it several times, at different times of the system clock, and
**  compares what it writes.
**
**  Usage: test_scotch_context_fixed_seed graph_file [seed|deterministic]
**    seed          : SCOTCH_contextOptionSetNum (SCOTCH_OPTIONNUMRANDOMFIXEDSEED, 1)
**    deterministic : SCOTCH_contextOptionSetNum (SCOTCH_OPTIONNUMDETERMINISTIC, 1)
**    (nothing)     : the options keep their initial values, which the
**                    SCOTCH_RANDOM_FIXED_SEED and SCOTCH_DETERMINISTIC
**                    environment variables may give
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define TESTPARTNBR                 8

int
main (
int                 argc,
char *              argv[])
{
  FILE *              fileptr;
  SCOTCH_Context      contdat;
  SCOTCH_Graph        grafdat;
  SCOTCH_Graph        cgrfdat;                    /* Context graph */
  SCOTCH_Strat        stradat;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num *        parttab;
  int                 optinum;

  SCOTCH_errorProg (argv[0]);

  optinum = -1;
  if (argc == 3) {
    if (strcmp (argv[2], "seed") == 0)
      optinum = SCOTCH_OPTIONNUMRANDOMFIXEDSEED;
    else if (strcmp (argv[2], "deterministic") == 0)
      optinum = SCOTCH_OPTIONNUMDETERMINISTIC;
  }
  if ((argc < 2) || (argc > 3) || ((argc == 3) && (optinum < 0))) {
    SCOTCH_errorPrint ("usage: %s graph_file [seed|deterministic]", argv[0]);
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

  if ((parttab = (SCOTCH_Num *) malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_contextInit (&contdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }
  if ((optinum >= 0) &&
      (SCOTCH_contextOptionSetNum (&contdat, optinum, 1) != 0)) {
    SCOTCH_errorPrint ("main: cannot set option");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_contextThreadSpawn (&contdat, 1, NULL) != 0) { /* One thread: no other source of variation */
    SCOTCH_errorPrint ("main: cannot set number of threads");
    exit (EXIT_FAILURE);
  }
  SCOTCH_graphInit (&cgrfdat);
  if (SCOTCH_contextBindGraph (&contdat, &grafdat, &cgrfdat) != 0) {
    SCOTCH_errorPrint ("main: cannot bind context");
    exit (EXIT_FAILURE);
  }

  SCOTCH_stratInit (&stradat);                    /* Default strategy */
  if (SCOTCH_graphPart (&cgrfdat, TESTPARTNBR, &stradat, parttab) != 0) {
    SCOTCH_errorPrint ("main: cannot partition graph");
    exit (EXIT_FAILURE);
  }

  for (vertnum = 0; vertnum < vertnbr; vertnum ++)
    printf (SCOTCH_NUMSTRING "\n", parttab[vertnum]);

  SCOTCH_stratExit   (&stradat);
  SCOTCH_graphExit   (&cgrfdat);                  /* Free the context graph before its bound context */
  SCOTCH_contextExit (&contdat);
  SCOTCH_graphExit   (&grafdat);
  free (parttab);

  exit (EXIT_SUCCESS);
}
