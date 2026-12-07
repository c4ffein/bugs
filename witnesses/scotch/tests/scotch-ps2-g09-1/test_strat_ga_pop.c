/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test bipartitions a graph with the genetic method, for a given
**  population size. A size below one is either refused when the
**  strategy string is parsed, or harmless: the partition is computed
**  and every vertex is in part 0 or 1. A size of one or more must be
**  accepted.
**
**  Usage: test_strat_ga_pop graph_file population_size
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
  SCOTCH_Context      contdat;
  SCOTCH_Graph        orggrafdat;                 /* Graph as loaded          */
  SCOTCH_Graph        grafdat;                    /* Graph bound to a context */
  SCOTCH_Strat        stradat;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num *        parttab;
  long                popunbr;
  char                strastr[64];
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s graph_file population_size", argv[0]);
    exit (EXIT_FAILURE);
  }
  popunbr = atol (argv[2]);

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  sprintf (strastr, "r{sep=a{pass=5,pop=%ld}}", popunbr);
  if (SCOTCH_stratGraphMap (&stradat, strastr) != 0) {
    if (popunbr >= 1) {
      SCOTCH_errorPrint ("main: valid strategy refused");
      exit (EXIT_FAILURE);
    }
    SCOTCH_stratExit (&stradat);                  /* An empty population may be refused */
    exit (EXIT_SUCCESS);
  }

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

  if ((SCOTCH_contextInit        (&contdat)          != 0) || /* One thread, same random numbers at every run */
      (SCOTCH_contextThreadSpawn (&contdat, 1, NULL) != 0)) {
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

  if ((parttab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  memset (parttab, ~0, vertnbr * sizeof (SCOTCH_Num));

  if (SCOTCH_graphPart (&grafdat, 2, &stradat, parttab) != 0) {
    SCOTCH_errorPrint ("main: cannot partition graph");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
    if ((parttab[vertnum] < 0) || (parttab[vertnum] > 1)) {
      SCOTCH_errorPrint ("main: invalid part %ld for vertex %ld", (long) parttab[vertnum], (long) vertnum);
      exit (EXIT_FAILURE);
    }
  }

  free (parttab);
  SCOTCH_graphExit   (&grafdat);
  SCOTCH_graphExit   (&orggrafdat);
  SCOTCH_contextExit (&contdat);
  SCOTCH_stratExit   (&stradat);

  exit (EXIT_SUCCESS);
}
