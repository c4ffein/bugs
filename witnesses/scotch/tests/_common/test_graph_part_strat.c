/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test partitions a graph with a given mapping strategy and a
**  given number of threads, and checks the partition: the routine
**  succeeds, every vertex is in a part of the range and, when a load
**  imbalance ratio is given, no part is heavier than the average part
**  load plus this ratio of the graph load.
**
**  Usage: test_graph_part_strat graph_file part_nbr strategy thread_nbr [imbalance_ratio]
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
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num *        velotab;
  SCOTCH_Num          velosum;
  SCOTCH_Num          partnbr;
  SCOTCH_Num          partnum;
  SCOTCH_Num *        parttab;
  SCOTCH_Num *        loadtab;
  double              loadmax;
  double              kbalval;
  int                 thrdnbr;
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 5) && (argc != 6)) {
    SCOTCH_errorPrint ("usage: %s graph_file part_nbr strategy thread_nbr [imbalance_ratio]", argv[0]);
    exit (EXIT_FAILURE);
  }
  partnbr = (SCOTCH_Num) atol (argv[2]);
  thrdnbr = atoi (argv[4]);
  kbalval = (argc == 6) ? atof (argv[5]) : -1.0;
  if ((partnbr < 1) || (thrdnbr < 1)) {
    SCOTCH_errorPrint ("main: invalid parameters");
    exit (EXIT_FAILURE);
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
  SCOTCH_graphData (&orggrafdat, &baseval, &vertnbr, NULL, NULL, &velotab, NULL, NULL, NULL, NULL);

  if ((SCOTCH_contextInit        (&contdat)                != 0) || /* Same threads and same random numbers at every run */
      (SCOTCH_contextThreadSpawn (&contdat, thrdnbr, NULL) != 0)) {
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

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratGraphMap (&stradat, argv[3]) != 0) {
    SCOTCH_errorPrint ("main: invalid strategy");
    exit (EXIT_FAILURE);
  }

  if (((parttab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) ||
      ((loadtab = malloc (partnbr * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  memset (parttab, ~0, vertnbr * sizeof (SCOTCH_Num));
  memset (loadtab,  0, partnbr * sizeof (SCOTCH_Num));

  if (SCOTCH_graphPart (&grafdat, partnbr, &stradat, parttab) != 0) {
    SCOTCH_errorPrint ("main: cannot partition graph");
    exit (EXIT_FAILURE);
  }

  for (vertnum = 0, velosum = 0; vertnum < vertnbr; vertnum ++) {
    SCOTCH_Num          veloval;

    if ((parttab[vertnum] < 0) || (parttab[vertnum] >= partnbr)) {
      SCOTCH_errorPrint ("main: invalid part %ld for vertex %ld", (long) parttab[vertnum], (long) (vertnum + baseval));
      exit (EXIT_FAILURE);
    }
    veloval = (velotab != NULL) ? velotab[vertnum] : 1;
    loadtab[parttab[vertnum]] += veloval;
    velosum                   += veloval;
  }

  if (kbalval >= 0.0) {
    loadmax = (double) velosum / (double) partnbr + (double) velosum * kbalval;
    for (partnum = 0; partnum < partnbr; partnum ++) {
      if ((double) loadtab[partnum] > loadmax) {
        SCOTCH_errorPrint ("main: part %ld has load %ld of %ld, above the bound of %.1lf", (long) partnum, (long) loadtab[partnum], (long) velosum, loadmax);
        exit (EXIT_FAILURE);
      }
    }
  }

  free (loadtab);
  free (parttab);
  SCOTCH_stratExit   (&stradat);
  SCOTCH_graphExit   (&grafdat);
  SCOTCH_graphExit   (&orggrafdat);
  SCOTCH_contextExit (&contdat);

  exit (EXIT_SUCCESS);
}
