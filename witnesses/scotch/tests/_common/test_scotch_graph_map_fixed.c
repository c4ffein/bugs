/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test maps a graph onto a complete graph architecture with
**  SCOTCH_graphMapFixed(), the first vertices of the graph being fixed,
**  vertex number i to part number i.
**
**  When every fixed part exists in the architecture, the mapping must
**  succeed, leave the fixed vertices where they were and put every
**  other vertex in a part of the architecture. When some fixed part
**  does not exist, that is, when there are more fixed vertices than
**  parts, the routine must return an error.
**
**  Usage: test_scotch_graph_map_fixed graph_file part_nbr fixed_vertex_nbr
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
  SCOTCH_Num          partnbr;
  SCOTCH_Num          vfixnbr;
  SCOTCH_Num *        parttab;
  FILE *              fileptr;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 4) {
    SCOTCH_errorPrint ("usage: %s graph_file part_nbr fixed_vertex_nbr", argv[0]);
    exit (EXIT_FAILURE);
  }
  partnbr = (SCOTCH_Num) atol (argv[2]);
  vfixnbr = (SCOTCH_Num) atol (argv[3]);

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

  if ((partnbr < 1) || (vfixnbr < 0) || (vfixnbr > vertnbr)) {
    SCOTCH_errorPrint ("main: invalid parameters");
    exit (EXIT_FAILURE);
  }

  if ((parttab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < vertnbr; vertnum ++)
    parttab[vertnum] = (vertnum < vfixnbr) ? vertnum : -1;

  if ((SCOTCH_archInit  (&archdat) != 0) ||
      (SCOTCH_stratInit (&stradat) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize architecture and strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archCmplt (&archdat, partnbr) != 0) {
    SCOTCH_errorPrint ("main: cannot create target architecture");
    exit (EXIT_FAILURE);
  }

  o = SCOTCH_graphMapFixed (&grafdat, &archdat, &stradat, parttab);

  if (vfixnbr > partnbr) {                        /* If some fixed parts do not exist */
    if (o == 0) {
      SCOTCH_errorPrint ("main: fixed parts %ld to %ld accepted in an architecture of %ld parts",
                         (long) partnbr, (long) (vfixnbr - 1), (long) partnbr);
      exit (EXIT_FAILURE);
    }
  }
  else {
    if (o != 0) {
      SCOTCH_errorPrint ("main: cannot map graph");
      exit (EXIT_FAILURE);
    }
    for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
      if ((vertnum < vfixnbr) && (parttab[vertnum] != vertnum)) {
        SCOTCH_errorPrint ("main: fixed vertex %ld moved from part %ld to part %ld",
                           (long) vertnum, (long) vertnum, (long) parttab[vertnum]);
        exit (EXIT_FAILURE);
      }
      if ((parttab[vertnum] < 0) || (parttab[vertnum] >= partnbr)) {
        SCOTCH_errorPrint ("main: vertex %ld mapped to part %ld, out of %ld parts",
                           (long) vertnum, (long) parttab[vertnum], (long) partnbr);
        exit (EXIT_FAILURE);
      }
    }
  }

  free (parttab);
  SCOTCH_stratExit (&stradat);
  SCOTCH_archExit  (&archdat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
