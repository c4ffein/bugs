/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a default strategy with no preference flag, then
**  with one of the two flags that tell which of speed and quality is
**  preferred, and checks that the flag is taken into account: the two
**  strategies, once saved, are not the same string.
**
**  Usage: test_strat_build_flag map|order
**    map   : SCOTCH_stratGraphMapBuild() and SCOTCH_STRATSPEED
**    order : SCOTCH_stratGraphOrderBuild() and SCOTCH_STRATQUALITY
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define STRATBUFSIZ                 8192

/* This routine builds a default strategy with
** the given flags and saves it into the given
** string buffer.
** It exits on error.
*/

static
void
stratBuildString (
const int                   ordeval,              /* Ordering strategy if set, else mapping */
const SCOTCH_Num            flagval,
char * const                buffptr)
{
  SCOTCH_Strat        stradat;
  FILE *              fileptr;
  size_t              bufflen;
  int                 o;

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  o = (ordeval != 0)
      ? SCOTCH_stratGraphOrderBuild (&stradat, flagval, 0, 0.2)
      : SCOTCH_stratGraphMapBuild   (&stradat, flagval, 4, 0.05);
  if (o != 0) {
    SCOTCH_errorPrint ("main: cannot build strategy");
    exit (EXIT_FAILURE);
  }

  if ((fileptr = tmpfile ()) == NULL) {
    SCOTCH_errorPrint ("main: cannot open temporary file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratSave (&stradat, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot save strategy");
    exit (EXIT_FAILURE);
  }
  rewind (fileptr);
  bufflen = fread (buffptr, 1, STRATBUFSIZ - 1, fileptr);
  buffptr[bufflen] = '\0';
  fclose (fileptr);

  SCOTCH_stratExit (&stradat);
}

int
main (
int                 argc,
char *              argv[])
{
  static char         bufftab[2][STRATBUFSIZ];
  int                 ordeval;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 2) ||
      ((strcmp (argv[1], "map") != 0) && (strcmp (argv[1], "order") != 0))) {
    SCOTCH_errorPrint ("usage: %s map|order", argv[0]);
    exit (EXIT_FAILURE);
  }
  ordeval = (strcmp (argv[1], "order") == 0);

  stratBuildString (ordeval, SCOTCH_STRATDEFAULT, bufftab[0]);
  stratBuildString (ordeval, (ordeval != 0) ? SCOTCH_STRATQUALITY : SCOTCH_STRATSPEED, bufftab[1]);

  if (strcmp (bufftab[0], bufftab[1]) == 0) {
    SCOTCH_errorPrint ((ordeval != 0)
                       ? "main: SCOTCH_stratGraphOrderBuild() builds with SCOTCH_STRATQUALITY the strategy that it builds with no flag"
                       : "main: SCOTCH_stratGraphMapBuild() builds with SCOTCH_STRATSPEED the strategy that it builds with no flag");
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
