/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test sets a strategy from a valid string, then gives the same
**  strategy a string that is not valid, which must be refused, and
**  partitions or orders a graph with the strategy all the same, as a
**  caller that did not look at the return value does.
**
**  The refused string must not have turned the strategy into another
**  valid one: either the computation fails, or it is made with the
**  strategy that was set before, which is then the one that
**  SCOTCH_stratSave() writes. The strategy is saved after the
**  computation only.
**
**  Usage: test_strat_set_fail map|order graph_file valid_strategy_string invalid_strategy_string
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define PARTNBR                     4
#define STRATBUFSIZ                 4096

/* This routine saves the strategy into the
** given string buffer.
** It exits on error.
*/

static
void
stratSaveString (
SCOTCH_Strat * const        straptr,
char * const                buffptr)
{
  FILE *              fileptr;
  size_t              bufflen;

  if ((fileptr = tmpfile ()) == NULL) {
    SCOTCH_errorPrint ("main: cannot open temporary file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratSave (straptr, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot save strategy");
    exit (EXIT_FAILURE);
  }
  rewind (fileptr);
  bufflen = fread (buffptr, 1, STRATBUFSIZ - 1, fileptr);
  buffptr[bufflen] = '\0';
  fclose (fileptr);
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num *        resutab;                    /* Part array, or permutation */
  FILE *              fileptr;
  char                bufftab[2][STRATBUFSIZ];
  int                 ordeval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 5) ||
      ((strcmp (argv[1], "map") != 0) && (strcmp (argv[1], "order") != 0))) {
    SCOTCH_errorPrint ("usage: %s map|order graph_file valid_strategy_string invalid_strategy_string", argv[0]);
    exit (EXIT_FAILURE);
  }
  ordeval = (strcmp (argv[1], "order") == 0);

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

  if ((resutab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  o = (ordeval != 0)
      ? SCOTCH_stratGraphOrder (&stradat, argv[3])
      : SCOTCH_stratGraphMap   (&stradat, argv[3]);
  if (o != 0) {
    SCOTCH_errorPrint ("main: cannot set strategy \"%s\"", argv[3]);
    exit (EXIT_FAILURE);
  }
  stratSaveString (&stradat, bufftab[0]);         /* The strategy that was set */

  o = (ordeval != 0)                              /* Error messages are expected */
      ? SCOTCH_stratGraphOrder (&stradat, argv[4])
      : SCOTCH_stratGraphMap   (&stradat, argv[4]);
  if (o == 0) {
    SCOTCH_errorPrint ("main: invalid strategy accepted: \"%s\"", argv[4]);
    exit (EXIT_FAILURE);
  }

  o = (ordeval != 0)                              /* An error message is expected if the strategy is no longer one */
      ? SCOTCH_graphOrder (&grafdat, &stradat, resutab, NULL, NULL, NULL, NULL)
      : SCOTCH_graphPart  (&grafdat, PARTNBR, &stradat, resutab);
  if (o == 0) {                                   /* If the computation was made, with which strategy */
    stratSaveString (&stradat, bufftab[1]);
    if (strcmp (bufftab[0], bufftab[1]) != 0) {
      bufftab[1][60] = '\0';                      /* The start of it tells which one it is */
      SCOTCH_errorPrint ("main: after \"%s\" was refused, the strategy is no longer \"%s\", and the %s was computed with \"%s...\"",
                         argv[4], bufftab[0], (ordeval != 0) ? "ordering" : "partition", bufftab[1]);
      exit (EXIT_FAILURE);
    }
  }

  free (resutab);
  SCOTCH_stratExit (&stradat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
