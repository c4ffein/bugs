/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls SCOTCH_dgraphBand(), SCOTCH_dgraphGrow() or
**  SCOTCH_dgraphCoarsen() on a small distributed graph that is not
**  bound to a context, while the preloaded allocation shim (fishim.c)
**  makes the allocation of the option values of the execution context
**  that the routine creates for itself fail (FI_FROM, FI_NTH).
**
**  The routine must report the failure: without its option values,
**  the context does not know what the user asked for (deterministic
**  behavior, fixed random seed).
**
**  Usage: test_scotch_dgraph_context_alloc band|grow|coarsen
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mpi.h>

#include "ptscotch.h"
#include "../_common/fishim.h"
#include "../_common/test_dgraph_chain.h"

#define VERTNBR                     8             /* Vertices per process                  */
#define DISTVAL                     2             /* Width of the band, distance of growth */

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 proclocnum;
  int                 thrdprolvl;
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Dgraph       rsltgrafdat;                /* Band graph or coarse graph */
  SCOTCH_Num *        vertloctab;
  SCOTCH_Num *        edgeloctab;
  SCOTCH_Num *        fronloctab;                 /* Frontier or seed array     */
  SCOTCH_Num *        worktab;                    /* Part or multinode array    */
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertgstnbr;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if ((argc != 2) ||
      ((strcmp (argv[1], "band") != 0) && (strcmp (argv[1], "grow") != 0) && (strcmp (argv[1], "coarsen") != 0))) {
    SCOTCH_errorPrint ("usage: %s band|grow|coarsen", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (fiLoaded () == 0) {                         /* No allocation can fail without the shim */
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    MPI_Finalize ();
    exit (77);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_rank (proccomm, &proclocnum);

  if ((SCOTCH_dgraphInit (&grafdat,     proccomm) != 0) ||
      (SCOTCH_dgraphInit (&rsltgrafdat, proccomm) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize graphs");
    exit (EXIT_FAILURE);
  }
  if (testDgraphChainBuild (&grafdat, proccomm, "ring", 0, VERTNBR, 0, &vertloctab, &edgeloctab) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphGhst (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot compute ghost edge array");
    exit (EXIT_FAILURE);
  }
  SCOTCH_dgraphData (&grafdat, &baseval, NULL, &vertlocnbr, NULL, &vertgstnbr, NULL, NULL, NULL,
                     NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);

  if (((fronloctab = malloc ((vertlocnbr + 1)     * sizeof (SCOTCH_Num))) == NULL) || /* Frontier and seed arrays are re-used as queue arrays */
      ((worktab    = malloc ((vertgstnbr * 2 + 1) * sizeof (SCOTCH_Num))) == NULL)) { /* Enough for part array and for multinode array        */
    SCOTCH_errorPrint ("main: cannot allocate arrays");
    exit (EXIT_FAILURE);
  }
  memset (worktab, ~0, vertgstnbr * sizeof (SCOTCH_Num));
  fronloctab[0] = baseval;                        /* First local vertex is the frontier, or the seed of a color */
  worktab[0]    = proclocnum;

  fiArm (-1);
  if (strcmp (argv[1], "band") == 0)
    o = SCOTCH_dgraphBand (&grafdat, 1, fronloctab, DISTVAL, &rsltgrafdat);
  else if (strcmp (argv[1], "grow") == 0)
    o = SCOTCH_dgraphGrow (&grafdat, 1, fronloctab, DISTVAL, worktab);
  else
    o = SCOTCH_dgraphCoarsen (&grafdat, 2, 0.8, SCOTCH_COARSENNONE, &rsltgrafdat, worktab);
  if (fiDisarm () == 0) {                         /* Allocation to fail no longer exists: nothing was tested */
    SCOTCH_errorPrint ("main: no allocation failed");
    MPI_Finalize ();
    exit (77);
  }
  if (o == 0) {
    SCOTCH_errorPrint ("main: failure of the allocation of the context options not reported");
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphExit (&rsltgrafdat);
  SCOTCH_dgraphExit (&grafdat);
  free (worktab);
  free (fronloctab);
  free (edgeloctab);
  free (vertloctab);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
