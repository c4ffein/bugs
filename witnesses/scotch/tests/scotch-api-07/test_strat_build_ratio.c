/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls one of the sequential default strategy builders,
**  first with a usual imbalance ratio, which must be accepted, then
**  with a ratio given on the command line. A ratio that makes no sense
**  may be refused or may yield a strategy: what the test asks is that
**  the builder returns. The overflow of a builder that writes the
**  ratio into a buffer too small for it is for the sanitizers, or for
**  the stack protector, to catch.
**
**  Usage: test_strat_build_ratio map|cluster|partovl|order|meshorder ratio
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

static
int
stratBuild (
SCOTCH_Strat * const        straptr,
const char * const          nameptr,
const double                ratival)
{
  if (strcmp (nameptr, "map") == 0)
    return (SCOTCH_stratGraphMapBuild (straptr, SCOTCH_STRATDEFAULT, 4, ratival));
  if (strcmp (nameptr, "cluster") == 0)
    return (SCOTCH_stratGraphClusterBuild (straptr, SCOTCH_STRATDEFAULT, 4, ratival, ratival));
  if (strcmp (nameptr, "partovl") == 0)
    return (SCOTCH_stratGraphPartOvlBuild (straptr, SCOTCH_STRATDEFAULT, 4, ratival));
  if (strcmp (nameptr, "order") == 0)
    return (SCOTCH_stratGraphOrderBuild (straptr, SCOTCH_STRATDEFAULT, 0, ratival));
  if (strcmp (nameptr, "meshorder") == 0)
    return (SCOTCH_stratMeshOrderBuild (straptr, SCOTCH_STRATDEFAULT, ratival));

  SCOTCH_errorPrint ("main: unknown builder \"%s\"", nameptr);
  exit (EXIT_FAILURE);
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Strat        stradat;
  double              ratival;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s map|cluster|partovl|order|meshorder ratio", argv[0]);
    exit (EXIT_FAILURE);
  }
  ratival = atof (argv[2]);

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (stratBuild (&stradat, argv[1], 0.05) != 0) {
    SCOTCH_errorPrint ("main: cannot build strategy with ratio 0.05");
    exit (EXIT_FAILURE);
  }
  SCOTCH_stratExit (&stradat);

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  o = stratBuild (&stradat, argv[1], ratival);    /* Refused or not, the builder must return */
  printf ("%s builder: ratio %s %s\n", argv[1], argv[2], (o == 0) ? "accepted" : "refused");
  SCOTCH_stratExit (&stradat);

  exit (EXIT_SUCCESS);
}
