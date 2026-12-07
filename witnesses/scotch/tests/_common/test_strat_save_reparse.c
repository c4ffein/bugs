/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test parses a graph ordering strategy string, saves the
**  strategy with SCOTCH_stratSave(), parses what was saved, and
**  checks that the strategy obtained is the one that was saved: it
**  orders the given graph in the same way, and it is saved as the
**  same string.
**
**  It is meant for strategies with a condition, the two branches of
**  which order the graph differently: when the test expression of
**  the saved strategy does not have the value of the original one,
**  the other branch is taken.
**
**  Usage: test_strat_save_reparse graph_file ordering_strategy_string
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define STRATBUFSIZ                 4096

/* This routine parses a graph ordering strategy
** string, saves the strategy into a string buffer,
** and orders the graph with it.
** It exits on error.
*/

static
void
stratParseSaveOrder (
const char * const          straptr,
char * const                buffptr,
SCOTCH_Graph * const        grafptr,
SCOTCH_Num * const          permtab,
SCOTCH_Num * const          cblkptr)
{
  SCOTCH_Strat        stradat;
  FILE *              fileptr;
  size_t              bufflen;

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratGraphOrder (&stradat, straptr) != 0) {
    SCOTCH_errorPrint ("main: cannot parse strategy \"%s\"", straptr);
    exit (EXIT_FAILURE);
  }

  if ((fileptr = tmpfile ()) == NULL) {
    SCOTCH_errorPrint ("main: cannot open temporary file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratSave (&stradat, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot save strategy \"%s\"", straptr);
    exit (EXIT_FAILURE);
  }
  rewind (fileptr);
  bufflen = fread (buffptr, 1, STRATBUFSIZ - 1, fileptr);
  buffptr[bufflen] = '\0';
  fclose (fileptr);

  SCOTCH_randomReset ();                          /* Same pseudo-random numbers for each ordering */
  if (SCOTCH_graphOrder (grafptr, &stradat, permtab, NULL, cblkptr, NULL, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot order graph with strategy \"%s\"", straptr);
    exit (EXIT_FAILURE);
  }

  SCOTCH_stratExit (&stradat);
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  FILE *              fileptr;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num *        permtab[2];
  SCOTCH_Num          cblktab[2];
  char                bufftab[2][STRATBUFSIZ];
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s graph_file ordering_strategy_string", argv[0]);
    exit (EXIT_FAILURE);
  }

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

  if (((permtab[0] = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) ||
      ((permtab[1] = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  stratParseSaveOrder (argv[2],    bufftab[0], &grafdat, permtab[0], &cblktab[0]); /* Original strategy */
  stratParseSaveOrder (bufftab[0], bufftab[1], &grafdat, permtab[1], &cblktab[1]); /* Saved strategy    */

  o = 0;
  if ((cblktab[0] != cblktab[1]) ||
      (memcmp (permtab[0], permtab[1], vertnbr * sizeof (SCOTCH_Num)) != 0)) {
    SCOTCH_errorPrint ("main: strategy \"%s\" orders the graph differently once saved as \"%s\"",
                       argv[2], bufftab[0]);
    o = 1;
  }
  if (strcmp (bufftab[0], bufftab[1]) != 0) {
    SCOTCH_errorPrint ("main: saved strategy \"%s\" is saved as \"%s\"", bufftab[0], bufftab[1]);
    o = 1;
  }

  free (permtab[1]);
  free (permtab[0]);
  SCOTCH_graphExit (&grafdat);

  exit ((o == 0) ? EXIT_SUCCESS : EXIT_FAILURE);
}
