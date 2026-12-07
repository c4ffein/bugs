/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test grows colors with SCOTCH_dgraphGrow() on a ring
**  distributed across the processes, from two seeds per process, its
**  first and its last vertices, at distance 1: in one sweep, every
**  process sends all of its ghost vertices to its neighbors, each
**  with its color.
**
**  It checks that the routine succeeds and that the neighbors of the
**  seeds, and only them, received the color of their seed.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mpi.h>

#include "ptscotch.h"
#include "../_common/test_dgraph_chain.h"

#define VERTNBR                     8             /* Vertices per process */

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 proclocnum;
  int                 thrdprolvl;
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Num *        vertloctab;
  SCOTCH_Num *        edgeloctab;
  SCOTCH_Num *        seedloctab;
  SCOTCH_Num *        partgsttab;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num          vertgstnbr;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_rank (proccomm, &proclocnum);

  if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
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
  SCOTCH_dgraphData (&grafdat, NULL, NULL, NULL, NULL, &vertgstnbr, NULL, NULL, NULL,
                     NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);

  if (((seedloctab = malloc ((VERTNBR + 1)    * sizeof (SCOTCH_Num))) == NULL) || /* Seed array is re-used as queue array */
      ((partgsttab = malloc ((vertgstnbr + 1) * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: cannot allocate seed and part arrays");
    exit (EXIT_FAILURE);
  }
  memset (partgsttab, ~0, vertgstnbr * sizeof (SCOTCH_Num));
  seedloctab[0] = 0;
  seedloctab[1] = VERTNBR - 1;
  partgsttab[0]           = 2 * proclocnum;
  partgsttab[VERTNBR - 1] = 2 * proclocnum + 1;

  if (SCOTCH_dgraphGrow (&grafdat, 2, seedloctab, 1, partgsttab) != 0) {
    SCOTCH_errorPrint ("main: cannot grow from seeds");
    exit (EXIT_FAILURE);
  }

  for (vertlocnum = 0; vertlocnum < VERTNBR; vertlocnum ++) {
    SCOTCH_Num          partval;

    partval = (vertlocnum <= 1) ? (2 * proclocnum) : ((vertlocnum >= (VERTNBR - 2)) ? (2 * proclocnum + 1) : -1);
    if (partgsttab[vertlocnum] != partval) {
      SCOTCH_errorPrint ("main: invalid part array");
      exit (EXIT_FAILURE);
    }
  }

  SCOTCH_dgraphExit (&grafdat);
  free (partgsttab);
  free (seedloctab);
  free (edgeloctab);
  free (vertloctab);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
