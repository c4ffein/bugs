/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls esmumps() on a 8 x 8 grid, making every memory
**  allocation of the call fail in turn, and checks that each time
**  esmumps() either returns an error or hands back what it is for:
**  the nv array filled and the pe array turned into the elimination
**  tree.
**
**  The allocations are made to fail by the preloaded fishim.so, which
**  FI_FROM restricts to the ones of some routines.
**
**  usage: test_esmumps_alloc [number]
**    number : the number of allocations to make fail, from the first
**             one. All of them by default
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"
#include "esmumps.h"
#include "../_common/fishim.h"

#define GRIDDIM                     8
#define VERTNBR                     (GRIDDIM * GRIDDIM)
#define NVUNSET                     -12345        /* No valid value of nv is negative */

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
  SCOTCH_Num          petab[VERTNBR];
  SCOTCH_Num          lentab[VERTNBR];
  SCOTCH_Num          iwtab[VERTNBR * 4];
  SCOTCH_Num          nvtab[VERTNBR];
  SCOTCH_Num          elentab[VERTNBR];
  SCOTCH_Num          lasttab[VERTNBR];
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenum;
  SCOTCH_Num          nvnbr;                      /* Number of cells of nv that were not written       */
  SCOTCH_Num          penbr;                      /* Number of cells of pe that are not tree links     */
  long                failnum;
  long                failmax;
  int                 failflag;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc > 2) {
    SCOTCH_errorPrint ("usage: %s [number]", argv[0]);
    exit (EXIT_FAILURE);
  }
  failmax = (argc == 2) ? atol (argv[1]) : -1;

  if (fiLoaded () == 0) {
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    exit (77);
  }

  for (failnum = 0; failnum != failmax; failnum ++) {
    for (vertnum = 0, edgenum = 1; vertnum < VERTNBR; vertnum ++) { /* Build grid graph, with indices from 1 */
      petab[vertnum] = edgenum;
      if ((vertnum % GRIDDIM) > 0)
        iwtab[edgenum ++ - 1] = vertnum;
      if ((vertnum % GRIDDIM) < (GRIDDIM - 1))
        iwtab[edgenum ++ - 1] = vertnum + 2;
      if (vertnum >= GRIDDIM)
        iwtab[edgenum ++ - 1] = vertnum - GRIDDIM + 1;
      if (vertnum < (VERTNBR - GRIDDIM))
        iwtab[edgenum ++ - 1] = vertnum + GRIDDIM + 1;
      lentab[vertnum] = edgenum - petab[vertnum];
      nvtab[vertnum]  = NVUNSET;
    }

    fiArm (failnum);
    o = esmumps (VERTNBR, edgenum - 1, petab, edgenum, lentab, iwtab, nvtab, elentab, lasttab);
    failflag = fiDisarm ();

    if (o == 0) {                                 /* On success, pe(i) is minus the father of i, or 0 for a root */
      for (vertnum = 0, nvnbr = penbr = 0; vertnum < VERTNBR; vertnum ++) {
        if (nvtab[vertnum] < 0)
          nvnbr ++;
        if ((petab[vertnum] > 0) || (petab[vertnum] < - VERTNBR))
          penbr ++;
      }
      if ((nvnbr != 0) || (penbr != 0)) {
        if (failflag != 0)
          SCOTCH_errorPrint ("main: esmumps returned 0 after allocation %ld failed, with %ld of %ld cells of nv not written and %ld cells of pe that are no tree links",
                             failnum, (long) nvnbr, (long) VERTNBR, (long) penbr);
        else
          SCOTCH_errorPrint ("main: invalid elimination tree");
        exit (EXIT_FAILURE);
      }
    }
    if (failflag == 0) {                          /* No allocation left to fail */
      if (o != 0) {
        SCOTCH_errorPrint ("main: cannot order graph");
        exit (EXIT_FAILURE);
      }
      break;
    }
  }
  if (failnum == 0) {
    SCOTCH_errorPrint ("main: no allocation was made to fail");
    exit (77);
  }

  exit (EXIT_SUCCESS);
}
