/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test maps a graph onto a complete graph with a mapping
**  strategy, given on the command line, which fails: its last method
**  is "c", the copy of the old mapping, and SCOTCH_graphMap() has no
**  old mapping to copy. The part array is that of a caller who keeps
**  a previous partition in it. The test checks that the failed call
**  leaves the array as it was.
**
**  Usage: test_scotch_graph_map_fail graph_file part_nbr strategy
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
  SCOTCH_Num          partnbr;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num *        parttab;
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 4) {
    SCOTCH_errorPrint ("usage: %s graph_file part_nbr strategy", argv[0]);
    exit (EXIT_FAILURE);
  }
  partnbr = (SCOTCH_Num) atol (argv[2]);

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

  if ((SCOTCH_archInit (&archdat) != 0) ||
      (SCOTCH_archCmplt (&archdat, partnbr) != 0)) {
    SCOTCH_errorPrint ("main: cannot create target architecture");
    exit (EXIT_FAILURE);
  }
  if ((SCOTCH_stratInit (&stradat) != 0) ||
      (SCOTCH_stratGraphMap (&stradat, argv[3]) != 0)) {
    SCOTCH_errorPrint ("main: cannot build mapping strategy");
    exit (EXIT_FAILURE);
  }

  if ((parttab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < vertnbr; vertnum ++) /* Previous partition of the caller */
    parttab[vertnum] = vertnum % partnbr;

  if (SCOTCH_graphMap (&grafdat, &archdat, &stradat, parttab) == 0) {
    SCOTCH_errorPrint ("main: mapping with strategy \"%s\" did not fail", argv[3]);
    exit (77);                                    /* Nothing to test */
  }

  for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
    if (parttab[vertnum] != (vertnum % partnbr)) {
      SCOTCH_errorPrint ("main: the mapping failed, yet the part of vertex %ld went from %ld to %ld",
                         (long) vertnum, (long) (vertnum % partnbr), (long) parttab[vertnum]);
      exit (EXIT_FAILURE);
    }
  }

  free (parttab);
  SCOTCH_stratExit (&stradat);
  SCOTCH_archExit  (&archdat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
