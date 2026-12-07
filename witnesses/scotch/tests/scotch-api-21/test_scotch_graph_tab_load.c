/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads a mapping file of one pair, "0 5", for a path graph
**  of four vertices labeled 0, 0, 1 and 2, and checks that
**  SCOTCH_graphTabLoad() gives the vertices no other part than the one
**  of the file: once the last pair of the file has been used, no vertex
**  can match any more, and the vertices labeled 1 and 2 stay unmapped.
**
**  Usage: test_scotch_graph_tab_load
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define VERTNBR                     4
#define PARTVAL                     5             /* The part in the mapping file */

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Num          verttab[VERTNBR + 1] = { 0, 1, 3, 5, 6 };
  SCOTCH_Num          edgetab[6]           = { 1, 0, 2, 1, 3, 2 };
  SCOTCH_Num          vlbltab[VERTNBR]     = { 0, 0, 1, 2 };
  SCOTCH_Num          parttab[VERTNBR];
  SCOTCH_Num          vertnum;
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 1) {
    SCOTCH_errorPrint ("usage: %s", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, 0, VERTNBR, verttab, NULL, NULL, vlbltab, 6, edgetab, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }

  if ((fileptr = tmpfile ()) == NULL) {
    SCOTCH_errorPrint ("main: cannot open temporary file");
    exit (EXIT_FAILURE);
  }
  fprintf (fileptr, "1\n0\t%d\n", PARTVAL);       /* One pair: label 0, part 5 */
  rewind  (fileptr);

  if (SCOTCH_graphTabLoad (&grafdat, parttab, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot load mapping");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  for (vertnum = 0; vertnum < VERTNBR; vertnum ++) {
    if ((parttab[vertnum] != PARTVAL) && (parttab[vertnum] != -1)) {
      SCOTCH_errorPrint ("main: vertex %ld given part %ld, which is not in the mapping file (parts are %ld %ld %ld %ld)",
                         (long) vertnum, (long) parttab[vertnum],
                         (long) parttab[0], (long) parttab[1], (long) parttab[2], (long) parttab[3]);
      exit (EXIT_FAILURE);
    }
  }
  if (((parttab[0] != PARTVAL) && (parttab[1] != PARTVAL)) || /* The pair of the file must have been used    */
      (parttab[2] != -1) || (parttab[3] != -1)) { /* And the vertices of other labels left unmapped        */
    SCOTCH_errorPrint ("main: invalid mapping (parts are %ld %ld %ld %ld)",
                       (long) parttab[0], (long) parttab[1], (long) parttab[2], (long) parttab[3]);
    exit (EXIT_FAILURE);
  }

  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
