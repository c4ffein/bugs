/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test maps a graph onto the variable-sized complete graph
**  ("varcmplt") with a given mapping strategy, and checks that
**  SCOTCH_graphMap() succeeds and that every vertex is mapped onto a
**  domain of the architecture.
**
**  On a variable-sized architecture, the number of domains is not
**  known beforehand: a method may yield up to as many domains as there
**  are vertices, whatever the size of the mapping it was given.
**
**  Usage: test_scotch_graph_map_vcmplt graph_file strategy
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num *        parttab;
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s graph_file strategy", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open graph file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphLoad (&grafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);
  SCOTCH_graphSize (&grafdat, &vertnbr, NULL);

  if ((SCOTCH_archInit   (&archdat) != 0) ||
      (SCOTCH_archVcmplt (&archdat) != 0)) {
    SCOTCH_errorPrint ("main: cannot build architecture");
    exit (EXIT_FAILURE);
  }
  if ((SCOTCH_stratInit     (&stradat)          != 0) ||
      (SCOTCH_stratGraphMap (&stradat, argv[2]) != 0)) {
    SCOTCH_errorPrint ("main: cannot build strategy");
    exit (EXIT_FAILURE);
  }

  if ((parttab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < vertnbr; vertnum ++)
    parttab[vertnum] = -1;

  if (SCOTCH_graphMap (&grafdat, &archdat, &stradat, parttab) != 0) {
    SCOTCH_errorPrint ("main: cannot map graph");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
    if (parttab[vertnum] < 0) {
      SCOTCH_errorPrint ("main: vertex %ld is not mapped (%ld)", (long) vertnum, (long) parttab[vertnum]);
      exit (EXIT_FAILURE);
    }
  }

  free (parttab);
  SCOTCH_stratExit (&stradat);
  SCOTCH_archExit  (&archdat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
