/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test parses a strategy string that is not valid and checks
**  that it is rejected, after which the strategy can still be freed.
**  The memory errors of a faulty error path (access through a null
**  pointer, partly built strategy that is never freed) are for the
**  sanitizers, or for the system, to catch.
**
**  Usage: test_strat_reject map|order invalid_strategy_string
**    map   : the string is given to SCOTCH_stratGraphMap()
**    order : the string is given to SCOTCH_stratGraphOrder()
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
  SCOTCH_Strat        stradat;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 3) ||
      ((strcmp (argv[1], "map") != 0) && (strcmp (argv[1], "order") != 0))) {
    SCOTCH_errorPrint ("usage: %s map|order invalid_strategy_string", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  o = (strcmp (argv[1], "map") == 0)              /* Error messages are expected */
      ? SCOTCH_stratGraphMap   (&stradat, argv[2])
      : SCOTCH_stratGraphOrder (&stradat, argv[2]);
  SCOTCH_stratExit (&stradat);

  if (o == 0) {
    SCOTCH_errorPrint ("main: invalid strategy accepted: \"%s\"", argv[2]);
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
