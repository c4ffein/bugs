/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test orders a distributed grid graph by nested dissection with
**  SCOTCH_dgraphOrderCompute(), the two separated parts being folded in
**  sequence (MPI is initialized without thread support), while the
**  preloaded allocation shim (allocshim.c) makes an allocation of the
**  fold of the first part fail on one process.
**
**  The last process holds no vertex, so that it can fail without any
**  other process waiting for its data in the fold that fails.
**
**  SCOTCH_dgraphOrderCompute() must return on every process, with an
**  error on the process that failed: a process which waits forever for
**  a peer that skipped the fold of the second part makes the test time
**  out.
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

#include "ptscotch.h"

#define GRIDSIZ                     16            /* Size of the grid; a multiple of the number of processes that hold it */

extern long                 fi_failed           (void) __attribute__ ((weak));

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 procglbnbr;
  int                 proclocnum;
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Dordering    ordedat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num          vertglbnum;
  SCOTCH_Num *        vertloctab;
  SCOTCH_Num          edgelocnum;
  SCOTCH_Num *        edgeloctab;
  int                 reduloctab[2];
  int                 reduglbtab[2];
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {   /* No thread support: folds cannot be concurrent */
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  if (procglbnbr < 3) {
    SCOTCH_errorPrint ("main: at least three processes are needed");
    exit (EXIT_FAILURE);
  }
  if (fi_failed == NULL) {                        /* No allocation can fail without the shim */
    MPI_Finalize ();
    exit (77);
  }

  vertlocnbr = (proclocnum < (procglbnbr - 1))    /* Rows are shared by all processes but the last one */
               ? (GRIDSIZ * (GRIDSIZ / (procglbnbr - 1))) : 0;
  vertglbnum = vertlocnbr * proclocnum;           /* Global number of first local vertex, if any */
  if (((vertloctab = malloc ((vertlocnbr + 1)     * sizeof (SCOTCH_Num))) == NULL) ||
      ((edgeloctab = malloc ((vertlocnbr * 4 + 1) * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertlocnum = edgelocnum = 0; vertlocnum < vertlocnbr; vertlocnum ++, vertglbnum ++) {
    vertloctab[vertlocnum] = edgelocnum;
    if ((vertglbnum % GRIDSIZ) > 0)
      edgeloctab[edgelocnum ++] = vertglbnum - 1;
    if ((vertglbnum % GRIDSIZ) < (GRIDSIZ - 1))
      edgeloctab[edgelocnum ++] = vertglbnum + 1;
    if (vertglbnum >= GRIDSIZ)
      edgeloctab[edgelocnum ++] = vertglbnum - GRIDSIZ;
    if (vertglbnum < (GRIDSIZ * (GRIDSIZ / (procglbnbr - 1)) * (procglbnbr - 1) - GRIDSIZ))
      edgeloctab[edgelocnum ++] = vertglbnum + GRIDSIZ;
  }
  vertloctab[vertlocnum] = edgelocnum;

  if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphBuild (&grafdat, 0, vertlocnbr, vertlocnbr, vertloctab, NULL, NULL, NULL,
                          edgelocnum, edgelocnum, edgeloctab, NULL, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphCheck (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid graph");
    exit (EXIT_FAILURE);
  }

  SCOTCH_stratInit (&stradat);
  if (SCOTCH_dgraphOrderInit (&grafdat, &ordedat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize ordering");
    exit (EXIT_FAILURE);
  }

  o = SCOTCH_dgraphOrderCompute (&grafdat, &ordedat, &stradat);

  reduloctab[0] = (fi_failed () != 0) ? 1 : 0;    /* Processes meet again, if all of them returned */
  reduloctab[1] = ((fi_failed () != 0) && (o == 0)) ? 1 : 0;
  if (MPI_Allreduce (reduloctab, reduglbtab, 2, MPI_INT, MPI_MAX, proccomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[0] == 0) {                       /* Allocation to fail no longer exists: nothing was tested */
    SCOTCH_errorPrint ("main: no allocation failed");
    MPI_Finalize ();
    exit (77);
  }
  if (reduglbtab[1] != 0) {
    SCOTCH_errorPrint ("main: ordering succeeded on a process that could not allocate memory");
    exit (EXIT_FAILURE);
  }

  MPI_Finalize ();                                /* Objects of a failed computation are left as they are */
  exit (EXIT_SUCCESS);
}
