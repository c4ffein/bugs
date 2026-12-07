/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test asks esmumps_strat1() for its ordering strategy string,
**  with the type of halo ordering given on the command line, and checks
**  that the string is an ordering strategy: SCOTCH_stratGraphOrder()
**  accepts it, and a graph is ordered with it.
**
**  Usage: test_esmumps_strat1 graph_file halo_ordering_type
**    halo_ordering_type : 0 for halo approximate minimum degree (HAMD),
**                         1 for halo approximate minimum fill (HAMF)
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"
#include "esmumps.h"

#define STRATMAX                    4096

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Ordering     ordedat;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num *        permtab;
  char                stratab[STRATMAX];
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s graph_file halo_ordering_type", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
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

  memset (stratab, 0, STRATMAX);                  /* One processor, leaves of 120 vertices, amalgamation as MUMPS asks for it */
  if (esmumps_strat1 (1, 120, atoi (argv[2]), 0, 100000, 0.08, 0, stdout, stratab) != 0) {
    SCOTCH_errorPrint ("main: cannot build strategy string");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratGraphOrder (&stradat, stratab) != 0) {
    SCOTCH_errorPrint ("main: strategy string of esmumps_strat1() is not an ordering strategy");
    exit (EXIT_FAILURE);
  }

  if ((permtab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphOrderInit (&grafdat, &ordedat, permtab, NULL, NULL, NULL, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize ordering");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphOrderCompute (&grafdat, &ordedat, &stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot order graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphOrderCheck (&grafdat, &ordedat) != 0) {
    SCOTCH_errorPrint ("main: invalid ordering");
    exit (EXIT_FAILURE);
  }

  SCOTCH_graphOrderExit (&grafdat, &ordedat);
  free (permtab);
  SCOTCH_stratExit (&stradat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
