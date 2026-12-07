/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads a graph, then an ordering of it from an ordering
**  file with SCOTCH_graphOrderLoad(), and checks either that a valid
**  file gives the permutation it holds, or that a file which is not
**  valid is rejected.  The memory errors of a loader that trusts what
**  it reads are for the sanitizers to catch.
**
**  Usage: test_graph_order_load graph_file ordering_file accept|reject
**    accept : the ordering must load, every line "vertex rank" of the
**             file must be found in the direct and in the inverse
**             permutation arrays, and the ordering must pass
**             SCOTCH_graphOrderCheck()
**    reject : SCOTCH_graphOrderLoad() must return an error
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
  SCOTCH_Ordering     ordedat;
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num *        permtab;
  SCOTCH_Num *        peritab;
  FILE *              fileptr;
  long                linenbr;
  long                linenum;
  int                 acptval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 4) ||
      ((strcmp (argv[3], "accept") != 0) && (strcmp (argv[3], "reject") != 0))) {
    SCOTCH_errorPrint ("usage: %s graph_file ordering_file accept|reject", argv[0]);
    exit (EXIT_FAILURE);
  }
  acptval = (strcmp (argv[3], "accept") == 0);

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file (1)");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphLoad (&grafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);
  SCOTCH_graphData (&grafdat, &baseval, &vertnbr, NULL, NULL, NULL, NULL, NULL, NULL, NULL);

  if (((permtab = calloc (vertnbr, sizeof (SCOTCH_Num))) == NULL) || /* Zeroed, so that a cell */
      ((peritab = calloc (vertnbr, sizeof (SCOTCH_Num))) == NULL)) { /* left unset is no index */
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphOrderInit (&grafdat, &ordedat, permtab, peritab, NULL, NULL, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize ordering");
    exit (EXIT_FAILURE);
  }

  if ((fileptr = fopen (argv[2], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file (2)");
    exit (EXIT_FAILURE);
  }
  o = SCOTCH_graphOrderLoad (&grafdat, &ordedat, fileptr);

  if (acptval == 0) {
    if (o == 0) {
      SCOTCH_errorPrint ("main: invalid ordering file accepted");
      exit (EXIT_FAILURE);
    }
  }
  else {
    if (o != 0) {
      SCOTCH_errorPrint ("main: cannot load ordering");
      exit (EXIT_FAILURE);
    }

    rewind (fileptr);                             /* Read the file again, as the manual describes it */
    if ((fscanf (fileptr, "%ld", &linenbr) != 1) ||
        (linenbr != (long) vertnbr)) {
      SCOTCH_errorPrint ("main: invalid test data (1)");
      exit (EXIT_FAILURE);
    }
    for (linenum = 0; linenum < linenbr; linenum ++) {
      long                vertval;
      long                rankval;

      if ((fscanf (fileptr, "%ld%ld", &vertval, &rankval) != 2) ||
          (vertval < (long) baseval) || (vertval >= (long) (baseval + vertnbr)) ||
          (rankval < (long) baseval) || (rankval >= (long) (baseval + vertnbr))) {
        SCOTCH_errorPrint ("main: invalid test data (2)");
        exit (EXIT_FAILURE);
      }
      if (permtab[vertval - baseval] != (SCOTCH_Num) rankval) {
        SCOTCH_errorPrint ("main: vertex %ld has rank %ld (%ld in the file)",
                           vertval, (long) permtab[vertval - baseval], rankval);
        exit (EXIT_FAILURE);
      }
      if (peritab[rankval - baseval] != (SCOTCH_Num) vertval) {
        SCOTCH_errorPrint ("main: rank %ld is the one of vertex %ld (%ld in the file)",
                           rankval, (long) peritab[rankval - baseval], vertval);
        exit (EXIT_FAILURE);
      }
    }

    if (SCOTCH_graphOrderCheck (&grafdat, &ordedat) != 0) {
      SCOTCH_errorPrint ("main: invalid ordering loaded");
      exit (EXIT_FAILURE);
    }
  }
  fclose (fileptr);

  SCOTCH_graphOrderExit (&grafdat, &ordedat);
  SCOTCH_graphExit      (&grafdat);
  free (peritab);
  free (permtab);

  exit (EXIT_SUCCESS);
}
