/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test computes a partition with overlap of a graph with
**  SCOTCH_graphPartOvl() and the given strategy string, which may be
**  empty, into a part array that it filled beforehand with a value
**  that is not a part number.
**
**  When the routine returns 0, the part array must hold a partition:
**  for every vertex, the number of a part, or -1 for a vertex of the
**  separator. A strategy that does nothing leaves the graph as every
**  partitioning method finds it, in one piece: it does not leave the
**  part array as the caller allocated it.
**
**  Usage: test_scotch_graph_part_ovl_written graph_file part_nbr strategy
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define PARTNONE                    7777          /* Not a part number */

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          partnbr;
  SCOTCH_Num *        parttab;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 4) {
    SCOTCH_errorPrint ("usage: %s graph_file part_nbr strategy", argv[0]);
    exit (EXIT_FAILURE);
  }
  partnbr = (SCOTCH_Num) atol (argv[2]);
  if ((partnbr < 1) || (partnbr >= PARTNONE)) {
    SCOTCH_errorPrint ("main: invalid number of parts");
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

  if ((SCOTCH_stratInit         (&stradat)          != 0) ||
      (SCOTCH_stratGraphPartOvl (&stradat, argv[3]) != 0)) {
    SCOTCH_errorPrint ("main: cannot build strategy");
    exit (EXIT_FAILURE);
  }

  if ((parttab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < vertnbr; vertnum ++)
    parttab[vertnum] = PARTNONE;

  if (SCOTCH_graphPartOvl (&grafdat, partnbr, &stradat, parttab) != 0) {
    SCOTCH_errorPrint ("main: cannot compute partition");
    exit (EXIT_FAILURE);
  }

  for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
    if ((parttab[vertnum] < -1) || (parttab[vertnum] >= partnbr)) {
      SCOTCH_errorPrint ("main: SCOTCH_graphPartOvl() returned 0 and vertex %ld has part number %ld%s",
                         (long) vertnum, (long) parttab[vertnum],
                         (parttab[vertnum] == PARTNONE) ? ", the value the array was filled with before the call" : "");
      exit (EXIT_FAILURE);
    }
  }

  free (parttab);
  SCOTCH_stratExit (&stradat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
