/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test makes the last memory allocation of SCOTCH_archBuild0()
**  fail, and checks that the failure is reported.
**
**  SCOTCH_archBuild0() computes the decomposition of a graph by
**  recursive bipartitioning and the distances between its vertices,
**  then, as its last step, allocates and fills the architecture itself
**  (archDecoArchBuild2()). When that allocation fails, there is no
**  architecture: the routine must not return 0.
**
**  The allocations of the call are counted on a first call, which must
**  succeed; a second, identical call is then run with the last of them
**  failing. The earlier ones are not this test's business.
**
**  Usage: test_scotch_arch_build0_alloc graph_file
*/

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"
#include "../_common/fishim.h"

/* The default strategy of SCOTCH_archBuild0(), built
** beforehand so that it is no allocation of the call.
*/

#define STRATSTR                    "(m{vert=50,low=h{pass=10},asc=f{move=100,bal=0.1}}f{move=100,bal=0.05})(/((load0=load)|(load0=0))?x;)"

int
main (
int                 argc,
char *              argv[])
{
  FILE *              fileptr;
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          vertnbr;
  long                allonbr;                    /* Number of allocations of a call */
  long                allotmp;
  int                 failval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }
  if (fiLoaded () == 0) {
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    exit (77);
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

  if ((SCOTCH_stratInit (&stradat) != 0) ||
      (SCOTCH_stratGraphBipart (&stradat, STRATSTR) != 0)) {
    SCOTCH_errorPrint ("main: cannot build strategy");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_archInit (&archdat) != 0) {          /* First call: count the allocations */
    SCOTCH_errorPrint ("main: cannot initialize architecture (1)");
    exit (EXIT_FAILURE);
  }
  SCOTCH_randomReset ();
  fiArm (LONG_MAX);                               /* None fails */
  o = SCOTCH_archBuild0 (&archdat, &grafdat, 0, NULL, &stradat);
  allonbr = fi_seen;
  fiDisarm ();
  if (o != 0) {
    SCOTCH_errorPrint ("main: cannot build architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archSize (&archdat) != vertnbr) {
    SCOTCH_errorPrint ("main: invalid architecture size");
    exit (EXIT_FAILURE);
  }
  SCOTCH_archExit (&archdat);
  if (allonbr < 3) {                              /* The work arrays, the distance arrays and the architecture, at least */
    SCOTCH_errorPrint ("main: only %ld allocations were counted", allonbr);
    exit (77);
  }

  if (SCOTCH_archInit (&archdat) != 0) {          /* Second call: the last allocation fails */
    SCOTCH_errorPrint ("main: cannot initialize architecture (2)");
    exit (EXIT_FAILURE);
  }
  SCOTCH_randomReset ();                          /* Same computation as the first call */
  fiArm (allonbr - 1);
  o = SCOTCH_archBuild0 (&archdat, &grafdat, 0, NULL, &stradat);
  allotmp = fi_seen;
  failval = fiDisarm ();
  if ((failval == 0) || (allotmp != allonbr)) {   /* If the two calls did not allocate alike */
    SCOTCH_errorPrint ("main: cannot make the last allocation fail (%ld allocations, then %ld)", allonbr, allotmp);
    exit (77);
  }
  if (o == 0) {
    SCOTCH_errorPrint ("main: failure of the last allocation not reported: 0 returned without an architecture"); /* Which cannot even be asked its size */
    exit (EXIT_FAILURE);
  }

  SCOTCH_archExit  (&archdat);
  SCOTCH_stratExit (&stradat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
