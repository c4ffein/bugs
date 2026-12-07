/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test maps a graph onto a complete graph architecture with
**  SCOTCH_graphMapFixed() or SCOTCH_graphRemapFixed(), the part array
**  of which holds, besides two vertices that are fixed and the -1 of
**  the movable ones, a negative value that is not -1 for two vertices.
**
**  The manual knows two kinds of values: -1 for a movable vertex, and
**  a part number for a fixed one. Whether the routine refuses another
**  negative value or takes it as the mark of a movable vertex, it must
**  do the same everywhere: either it returns an error, or it returns a
**  mapping in which the two fixed vertices did not move and every
**  vertex is in a part of the architecture. The memory errors of a
**  routine that counts these vertices as fixed in one place and as
**  movable in another are for the sanitizers to catch.
**
**  Usage: test_scotch_graph_map_fixed_negative map|remap graph_file part_nbr negative_value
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
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          partnbr;
  SCOTCH_Num          pnegval;
  SCOTCH_Num *        parttab;
  SCOTCH_Num *        parotab;
  FILE *              fileptr;
  int                 remaval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 5) ||
      ((strcmp (argv[1], "map") != 0) && (strcmp (argv[1], "remap") != 0))) {
    SCOTCH_errorPrint ("usage: %s map|remap graph_file part_nbr negative_value", argv[0]);
    exit (EXIT_FAILURE);
  }
  remaval = (strcmp (argv[1], "remap") == 0);
  partnbr = (SCOTCH_Num) atol (argv[3]);
  pnegval = (SCOTCH_Num) atol (argv[4]);

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[2], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphLoad (&grafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);
  SCOTCH_graphSize (&grafdat, &vertnbr, NULL);

  if ((partnbr < 2) || (pnegval >= 0) || (vertnbr < 32)) {
    SCOTCH_errorPrint ("main: invalid parameters");
    exit (EXIT_FAILURE);
  }

  if (((parttab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) ||
      ((parotab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
    parttab[vertnum] = -1;                        /* Vertex is movable       */
    parotab[vertnum] = vertnum % partnbr;         /* Old part, for remapping */
  }
  parttab[0]           = 0;                       /* Two fixed vertices */
  parttab[vertnbr - 1] = partnbr - 1;
  parttab[5]           =                          /* Two vertices that are neither fixed nor marked as movable */
  parttab[20]          = pnegval;

  if ((SCOTCH_archInit  (&archdat) != 0) ||
      (SCOTCH_stratInit (&stradat) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize architecture and strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archCmplt (&archdat, partnbr) != 0) {
    SCOTCH_errorPrint ("main: cannot create target architecture");
    exit (EXIT_FAILURE);
  }

  o = (remaval != 0)                              /* An error message is expected if the value is refused */
      ? SCOTCH_graphRemapFixed (&grafdat, &archdat, parotab, 0.5, NULL, &stradat, parttab)
      : SCOTCH_graphMapFixed   (&grafdat, &archdat, &stradat, parttab);

  if (o == 0) {                                   /* If the value was taken as the mark of a movable vertex */
    if ((parttab[0] != 0) || (parttab[vertnbr - 1] != (partnbr - 1))) {
      SCOTCH_errorPrint ("main: fixed vertices moved to parts %ld and %ld",
                         (long) parttab[0], (long) parttab[vertnbr - 1]);
      exit (EXIT_FAILURE);
    }
    for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
      if ((parttab[vertnum] < 0) || (parttab[vertnum] >= partnbr)) {
        SCOTCH_errorPrint ("main: mapping computed, but vertex %ld is in part %ld, out of %ld parts",
                           (long) vertnum, (long) parttab[vertnum], (long) partnbr);
        exit (EXIT_FAILURE);
      }
    }
  }

  free (parotab);
  free (parttab);
  SCOTCH_stratExit (&stradat);
  SCOTCH_archExit  (&archdat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
