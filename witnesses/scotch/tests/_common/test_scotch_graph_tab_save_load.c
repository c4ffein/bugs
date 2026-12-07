/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads a graph with the given base value (-1 to keep the
**  one of the file), gives every vertex a part of its own, saves the
**  part array with SCOTCH_graphTabSave() and loads it back with
**  SCOTCH_graphTabLoad(): the file that the former writes must be
**  accepted by the latter, and every vertex must get its part back,
**  whether the graph has vertex labels or not, whatever its base
**  value and its number of vertices, none included.
**
**  Usage: test_scotch_graph_tab_save_load graph_file base
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define FILENAME                    "parts.map"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num *        vlbltab;
  SCOTCH_Num *        savetab;                    /* Part array that is saved      */
  SCOTCH_Num *        loadtab;                    /* Part array that is loaded     */
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s graph_file base", argv[0]);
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
  if (SCOTCH_graphLoad (&grafdat, fileptr, (SCOTCH_Num) atol (argv[2]), 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);
  SCOTCH_graphData (&grafdat, &baseval, &vertnbr, NULL, NULL, NULL, &vlbltab, NULL, NULL, NULL);

  if (((savetab = malloc ((vertnbr + 1) * sizeof (SCOTCH_Num))) == NULL) ||
      ((loadtab = malloc ((vertnbr + 1) * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
    savetab[vertnum] = vertnbr - 1 - vertnum;     /* No two vertices in the same part */
    loadtab[vertnum] = -2;                        /* Neither a part nor "no part"     */
  }

  if ((fileptr = fopen (FILENAME, "w+")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open part file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphTabSave (&grafdat, savetab, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot save part array");
    exit (EXIT_FAILURE);
  }
  rewind (fileptr);
  if (SCOTCH_graphTabLoad (&grafdat, loadtab, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot load back the part array saved for a graph of %ld vertices", (long) vertnbr);
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
    if (loadtab[vertnum] != savetab[vertnum]) {
      if (vlbltab != NULL)
        SCOTCH_errorPrint ("main: vertex %ld (label %ld, base %ld) saved in part %ld is loaded in part %ld",
                           (long) (vertnum + baseval), (long) vlbltab[vertnum], (long) baseval,
                           (long) savetab[vertnum], (long) loadtab[vertnum]);
      else
        SCOTCH_errorPrint ("main: vertex %ld (base %ld) saved in part %ld is loaded in part %ld",
                           (long) (vertnum + baseval), (long) baseval,
                           (long) savetab[vertnum], (long) loadtab[vertnum]);
      exit (EXIT_FAILURE);
    }
  }

  free (loadtab);
  free (savetab);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
