/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks that SCOTCH_contextOptionSetNum() acts according
**  to the number of the option it is given, not to its value, and
**  that SCOTCH_contextOptionParse() does the same for every selector
**  of its string and reports the errors:
**  - each of the two options takes the value it is given;
**  - setting the deterministic option sets the fixed random seed
**    option, and unsetting it leaves the latter as it is;
**  - an invalid option number or selector is refused.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

/* This routine checks the values of
** the two options of the context.
*/

static
void
testCheck (
SCOTCH_Context * const      contptr,
const char * const          textptr,              /* What was just done                     */
const SCOTCH_Num            deteval,              /* Wanted value of deterministic option   */
const SCOTCH_Num            rafival)              /* Wanted value of fixed seed option      */
{
  SCOTCH_Num          detetmp;
  SCOTCH_Num          rafitmp;

  if ((SCOTCH_contextOptionGetNum (contptr, SCOTCH_OPTIONNUMDETERMINISTIC,   &detetmp) != 0) ||
      (SCOTCH_contextOptionGetNum (contptr, SCOTCH_OPTIONNUMRANDOMFIXEDSEED, &rafitmp) != 0)) {
    SCOTCH_errorPrint ("testCheck: cannot get option values");
    exit (EXIT_FAILURE);
  }
  if ((detetmp != deteval) || (rafitmp != rafival)) {
    SCOTCH_errorPrint ("testCheck: after %s, deterministic option is " SCOTCH_NUMSTRING " and fixed random seed option is " SCOTCH_NUMSTRING
                       ", instead of " SCOTCH_NUMSTRING " and " SCOTCH_NUMSTRING,
                       textptr, detetmp, rafitmp, deteval, rafival);
    exit (EXIT_FAILURE);
  }
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Context      contdat;

  SCOTCH_errorProg (argv[0]);

  if (SCOTCH_contextInit (&contdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }

  if ((SCOTCH_contextOptionSetNum (&contdat, SCOTCH_OPTIONNUMDETERMINISTIC,   0) != 0) || /* Known initial state */
      (SCOTCH_contextOptionSetNum (&contdat, SCOTCH_OPTIONNUMRANDOMFIXEDSEED, 0) != 0)) {
    SCOTCH_errorPrint ("main: cannot set options (1)");
    exit (EXIT_FAILURE);
  }
  testCheck (&contdat, "setting both options to 0", 0, 0);

  if (SCOTCH_contextOptionSetNum (&contdat, SCOTCH_OPTIONNUMRANDOMFIXEDSEED, 1) != 0) {
    SCOTCH_errorPrint ("main: cannot set options (2)");
    exit (EXIT_FAILURE);
  }
  testCheck (&contdat, "setting the fixed random seed option to 1", 0, 1);

  if (SCOTCH_contextOptionSetNum (&contdat, SCOTCH_OPTIONNUMRANDOMFIXEDSEED, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot set options (3)");
    exit (EXIT_FAILURE);
  }
  testCheck (&contdat, "setting the fixed random seed option to 0", 0, 0);

  if (SCOTCH_contextOptionSetNum (&contdat, SCOTCH_OPTIONNUMDETERMINISTIC, 1) != 0) {
    SCOTCH_errorPrint ("main: cannot set options (4)");
    exit (EXIT_FAILURE);
  }
  testCheck (&contdat, "setting the deterministic option to 1", 1, 1);

  if (SCOTCH_contextOptionSetNum (&contdat, SCOTCH_OPTIONNUMDETERMINISTIC, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot set options (5)");
    exit (EXIT_FAILURE);
  }
  testCheck (&contdat, "setting the deterministic option to 0", 0, 1);

  if ((SCOTCH_contextOptionSetNum (&contdat, SCOTCH_OPTIONNUMNBR, 0) == 0) || /* For both values, as the routine once looked at them */
      (SCOTCH_contextOptionSetNum (&contdat, SCOTCH_OPTIONNUMNBR, 1) == 0) ||
      (SCOTCH_contextOptionSetNum (&contdat, -1, 0) == 0) ||
      (SCOTCH_contextOptionSetNum (&contdat, -1, 1) == 0)) {
    SCOTCH_errorPrint ("main: invalid option number accepted");
    exit (EXIT_FAILURE);
  }
  testCheck (&contdat, "refusing invalid option numbers", 0, 1);

  if (SCOTCH_contextOptionParse (&contdat, "r") != 0) {
    SCOTCH_errorPrint ("main: cannot parse option string (1)");
    exit (EXIT_FAILURE);
  }
  testCheck (&contdat, "parsing \"r\"", 0, 0);

  if (SCOTCH_contextOptionParse (&contdat, "f") != 0) {
    SCOTCH_errorPrint ("main: cannot parse option string (2)");
    exit (EXIT_FAILURE);
  }
  testCheck (&contdat, "parsing \"f\"", 0, 1);

  if (SCOTCH_contextOptionParse (&contdat, "r, d") != 0) {
    SCOTCH_errorPrint ("main: cannot parse option string (3)");
    exit (EXIT_FAILURE);
  }
  testCheck (&contdat, "parsing \"r, d\"", 1, 1);

  if (SCOTCH_contextOptionParse (&contdat, "u") != 0) {
    SCOTCH_errorPrint ("main: cannot parse option string (4)");
    exit (EXIT_FAILURE);
  }
  testCheck (&contdat, "parsing \"u\"", 0, 1);

  if ((SCOTCH_contextOptionParse (&contdat, "x")   == 0) ||
      (SCOTCH_contextOptionParse (&contdat, "r,x") == 0) ||
      (SCOTCH_contextOptionParse (&contdat, "1")   == 0)) {
    SCOTCH_errorPrint ("main: invalid option string accepted");
    exit (EXIT_FAILURE);
  }

  SCOTCH_contextExit (&contdat);

  exit (EXIT_SUCCESS);
}
