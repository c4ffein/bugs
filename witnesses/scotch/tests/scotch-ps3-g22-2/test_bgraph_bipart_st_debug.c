/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks the consistency test that bgraphBipartSt() makes,
**  in a library compiled with SCOTCH_DEBUG_BGRAPH2, on the result of
**  the condition of a conditional strategy: the result must be a
**  logical value.  It hands bgraphBipartSt() two conditional
**  strategies built by hand, the test of which is a constant: a
**  logical constant, which must be accepted, and an integer constant,
**  which the strategy parser would never produce and which must be
**  rejected.
**
**  It is run by check.sh, against bgraph_bipart_st.c compiled with
**  SCOTCH_DEBUG_BGRAPH2: without that macro the library makes no such
**  test.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/parser.h"
#include "../libscotch/graph.h"
#include "../libscotch/arch.h"
#include "../libscotch/bgraph.h"
#include "../libscotch/bgraph_bipart_st.h"

#include "scotch.h"

/*********************/
/*                   */
/* The main routine. */
/*                   */
/*********************/

int
main (
int                 argc,
char *              argv[])
{
  Bgraph              grafdat;                    /* Never read: the strategies run no method */
  Strat               emptdat;                    /* Empty strategy                           */
  Strat               conddat;                    /* Conditional strategy                     */
  StratTest           testdat;                    /* Its test: a constant                     */

  SCOTCH_errorProg (argv[0]);

  memSet (&grafdat, 0, sizeof (Bgraph));

  memSet (&emptdat, 0, sizeof (Strat));
  emptdat.tablptr = &bgraphbipartststratab;
  emptdat.typeval = STRATNODEEMPTY;

  memSet (&testdat, 0, sizeof (StratTest));
  testdat.testval = STRATTESTVAL;

  memSet (&conddat, 0, sizeof (Strat));
  conddat.tablptr                 = &bgraphbipartststratab;
  conddat.typeval                 = STRATNODECOND;
  conddat.data.conddat.testptr    = &testdat;
  conddat.data.conddat.stratab[0] = &emptdat;
  conddat.data.conddat.stratab[1] = NULL;

  testdat.nodeval         = STRATPARAMLOG;        /* "If true then do nothing" */
  testdat.data.val.vallog = 1;
  if (bgraphBipartSt (&grafdat, &conddat) != 0) {
    SCOTCH_errorPrint ("main: condition with a logical test rejected");
    exit (EXIT_FAILURE);
  }

  testdat.nodeval         = STRATPARAMINT;        /* "If 1 then do nothing": 1 is not a logical value */
  testdat.data.val.valint = 1;
  if (bgraphBipartSt (&grafdat, &conddat) == 0) {
    SCOTCH_errorPrint ("main: condition with an integer test accepted by bgraphBipartSt compiled with SCOTCH_DEBUG_BGRAPH2");
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
