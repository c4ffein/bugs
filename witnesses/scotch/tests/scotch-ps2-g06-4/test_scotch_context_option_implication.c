/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks that a context never has the deterministic option
**  set without the fixed random seed option, whatever the way and the
**  order in which the two options were set. The manual says that "a
**  deterministic behavior implies the use of a fixed random seed".
**
**  The initial values of the options are the ones of the library and
**  of the SCOTCH_DETERMINISTIC and SCOTCH_RANDOM_FIXED_SEED environment
**  variables. The settings of the command line are then applied in
**  order. A setting that the library refuses is not an error: refusing
**  a variable seed in a deterministic context is one way to keep the
**  implication.
**
**  Usage: test_scotch_context_option_implication [setting...]
**    parse:string : SCOTCH_contextOptionParse (string)
**    det=value    : SCOTCH_contextOptionSetNum (SCOTCH_OPTIONNUMDETERMINISTIC, value)
**    seed=value   : SCOTCH_contextOptionSetNum (SCOTCH_OPTIONNUMRANDOMFIXEDSEED, value)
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
  SCOTCH_Context      contdat;
  SCOTCH_Num          deteval;
  SCOTCH_Num          rafival;
  int                 argnum;

  SCOTCH_errorProg (argv[0]);

  if (SCOTCH_contextInit (&contdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }

  for (argnum = 1; argnum < argc; argnum ++) {
    if (strncmp (argv[argnum], "parse:", 6) == 0)
      SCOTCH_contextOptionParse (&contdat, argv[argnum] + 6);
    else if (strncmp (argv[argnum], "det=", 4) == 0)
      SCOTCH_contextOptionSetNum (&contdat, SCOTCH_OPTIONNUMDETERMINISTIC, (SCOTCH_Num) atoi (argv[argnum] + 4));
    else if (strncmp (argv[argnum], "seed=", 5) == 0)
      SCOTCH_contextOptionSetNum (&contdat, SCOTCH_OPTIONNUMRANDOMFIXEDSEED, (SCOTCH_Num) atoi (argv[argnum] + 5));
    else {
      SCOTCH_errorPrint ("usage: %s [parse:string|det=value|seed=value]...", argv[0]);
      exit (EXIT_FAILURE);
    }
  }

  if ((SCOTCH_contextOptionGetNum (&contdat, SCOTCH_OPTIONNUMDETERMINISTIC,   &deteval) != 0) ||
      (SCOTCH_contextOptionGetNum (&contdat, SCOTCH_OPTIONNUMRANDOMFIXEDSEED, &rafival) != 0)) {
    SCOTCH_errorPrint ("main: cannot get option values");
    exit (EXIT_FAILURE);
  }
  if ((deteval != 0) && (rafival == 0)) {
    SCOTCH_errorPrint ("main: deterministic option is " SCOTCH_NUMSTRING " while fixed random seed option is " SCOTCH_NUMSTRING,
                       deteval, rafival);
    exit (EXIT_FAILURE);
  }

  SCOTCH_contextExit (&contdat);

  exit (EXIT_SUCCESS);
}
