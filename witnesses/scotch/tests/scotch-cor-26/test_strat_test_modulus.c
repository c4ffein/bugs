/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test bipartitions a graph with a mapping strategy the
**  condition of which computes an integer modulus that the processor
**  cannot compute, and checks what the library makes of it. The
**  condition is the whole of the strategy, so that it is evaluated
**  once, on the graph itself.
**
**  Usage: test_strat_test_modulus graph_file zero|minus-one
**    zero      : modulus by zero. It has no value: either the
**                strategy string is rejected, or the partitioning
**                routine returns an error
**    minus-one : modulus of the smallest SCOTCH_Num by -1. Its value
**                is zero: the graph is partitioned
*/

#include <stdint.h>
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
  SCOTCH_Strat        stradat;
  FILE *              fileptr;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num *        parttab;
  char                strastr[256];
  int                 zeroval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 3) ||
      ((strcmp (argv[2], "zero") != 0) && (strcmp (argv[2], "minus-one") != 0))) {
    SCOTCH_errorPrint ("usage: %s graph_file zero|minus-one", argv[0]);
    exit (EXIT_FAILURE);
  }
  zeroval = (strcmp (argv[2], "zero") == 0);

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

  if ((parttab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  if (zeroval != 0)
    sprintf (strastr, "/(vert%%0>1)?r:r;");
  else                                            /* The smallest number is written as (0 - max - 1) */
    sprintf (strastr, "/((0-" SCOTCH_NUMSTRING "-1)%%(0-1)>1)?r:r;", (SCOTCH_Num) SCOTCH_NUMMAX);

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  o = SCOTCH_stratGraphMap (&stradat, strastr);
  if (o != 0) {
    if (zeroval == 0) {
      SCOTCH_errorPrint ("main: cannot parse strategy \"%s\"", strastr);
      exit (EXIT_FAILURE);
    }
  }
  else {
    o = SCOTCH_graphPart (&grafdat, 2, &stradat, parttab); /* An error message is expected for modulus by zero */
    if ((zeroval != 0) && (o == 0)) {
      SCOTCH_errorPrint ("main: modulus by zero not reported with strategy \"%s\"", strastr);
      exit (EXIT_FAILURE);
    }
    if ((zeroval == 0) && (o != 0)) {
      SCOTCH_errorPrint ("main: cannot partition graph with strategy \"%s\"", strastr);
      exit (EXIT_FAILURE);
    }
  }

  SCOTCH_stratExit (&stradat);
  free             (parttab);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
