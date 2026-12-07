/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds the band graph of a distributed ring through the
**  Fortran interface of SCOTCH_dgraphBand(), "scotchfdgraphband",
**  called as a Fortran compiler that appends an underscore to external
**  names does: every argument is passed by reference, the number of
**  seed vertices and the distance included. The only seed is the first
**  vertex of the first process. With a distance of two, the band graph
**  must be the path of five vertices centered on the seed, two of
**  which belong to the last process.
**
**  usage: test_scotch_dgraph_band_f
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

#include "ptscotch.h"
#include "../_common/test_dgraph_chain.h"

#define VERTLOCNBR                  6             /* Number of vertices per process */
#define DISTVAL                     2

void                        scotchfdgraphband_  (SCOTCH_Dgraph * const, const SCOTCH_Num * const, SCOTCH_Num * const, const SCOTCH_Num * const, SCOTCH_Dgraph * const, int * const);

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
  MPI_Comm            proccomm;
  int                 procglbnbr;
  int                 proclocnum;
  SCOTCH_Dgraph       orggrafdat;
  SCOTCH_Dgraph       bndgrafdat;
  SCOTCH_Num *        vertloctab;
  SCOTCH_Num *        edgeloctab;
  SCOTCH_Num          seedloctab[VERTLOCNBR];     /* Seed array is also used as a queue of local vertices */
  SCOTCH_Num          seedlocnbr;
  SCOTCH_Num          distval;
  SCOTCH_Num          bndvertglbnbr;
  SCOTCH_Num          bndedgeglbnbr;
  int                 revaval;
  int                 chekloctab[1];
  int                 chekglbtab[1];

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }
  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  if ((SCOTCH_dgraphInit (&orggrafdat, proccomm) != 0) ||
      (SCOTCH_dgraphInit (&bndgrafdat, proccomm) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize distributed graphs");
    exit (EXIT_FAILURE);
  }
  if (testDgraphChainBuild (&orggrafdat, proccomm, "ring", 0, VERTLOCNBR, 0, &vertloctab, &edgeloctab) != 0) {
    SCOTCH_errorPrint ("main: cannot build distributed graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphCheck (&orggrafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid distributed graph");
    exit (EXIT_FAILURE);
  }

  seedloctab[0] = 0;                              /* First local vertex, on first process only */
  seedlocnbr    = (proclocnum == 0) ? 1 : 0;
  distval       = DISTVAL;

  revaval = -1;
  scotchfdgraphband_ (&orggrafdat, &seedlocnbr, seedloctab, &distval, &bndgrafdat, &revaval);

  chekloctab[0] = (revaval != 0) ? 1 : 0;
  if (MPI_Allreduce (chekloctab, chekglbtab, 1, MPI_INT, MPI_SUM, proccomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }
  if (chekglbtab[0] != 0) {
    SCOTCH_errorPrint ("main: scotchfdgraphband fails on %d of %d processes", chekglbtab[0], procglbnbr);
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_dgraphCheck (&bndgrafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid band graph");
    exit (EXIT_FAILURE);
  }
  SCOTCH_dgraphSize (&bndgrafdat, &bndvertglbnbr, NULL, &bndedgeglbnbr, NULL);
  if ((bndvertglbnbr != (2 * DISTVAL + 1)) ||
      (bndedgeglbnbr != (4 * DISTVAL))) {
    SCOTCH_errorPrint ("main: band graph has %d vertices and %d arcs, should have %d and %d",
                       (int) bndvertglbnbr, (int) bndedgeglbnbr, 2 * DISTVAL + 1, 4 * DISTVAL);
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphExit (&bndgrafdat);
  SCOTCH_dgraphExit (&orggrafdat);
  free (edgeloctab);
  free (vertloctab);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
