/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test makes every memory allocation that SCOTCH_dgraphHalo()
**  performs on one process fail in turn, and checks that the routine
**  then returns an error on every process.  When no allocation fails,
**  it checks that each ghost vertex received the value of the vertex
**  it stands for.
**
**  Usage: test_scotch_dgraph_halo_alloc graph_file failing_process
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

#include "ptscotch.h"
#include "../_common/fishim.h"

int
main (
int                 argc,
char *              argv[])
{
  int                 procglbnbr;
  int                 proclocnum;
  int                 procfalnum;                 /* Process the allocations of which fail */
  MPI_Comm            proccomm;
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num          vertlocadj;                 /* Global number of first local vertex */
  SCOTCH_Num          vertgstnbr;
  SCOTCH_Num          edgelocnbr;
  SCOTCH_Num          edgelocnum;
  SCOTCH_Num *        edgeloctab;
  SCOTCH_Num *        edgegsttab;
  SCOTCH_Num *        datagsttab;
  FILE *              fileptr;
  int                 thrdprolvl;
  long                failnum;
  int                 reduloctab[2];
  int                 reduglbtab[2];
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s graph_file failing_process", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (fiLoaded () == 0) {
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    MPI_Finalize ();
    exit (77);
  }

  MPI_Comm_size (MPI_COMM_WORLD, &procglbnbr);
  MPI_Comm_rank (MPI_COMM_WORLD, &proclocnum);
  procfalnum = atoi (argv[2]);
  if ((procfalnum < 0) || (procfalnum >= procglbnbr)) {
    SCOTCH_errorPrint ("main: invalid failing process number");
    exit (EXIT_FAILURE);
  }

  if (MPI_Comm_dup (MPI_COMM_WORLD, &proccomm) != MPI_SUCCESS) { /* The test agrees on results on a communicator of its own */
    SCOTCH_errorPrint ("main: cannot duplicate communicator");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  fileptr = NULL;
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[1], "r")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open graph file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphLoad (&grafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  if (fileptr != NULL)
    fclose (fileptr);

  if (SCOTCH_dgraphGhst (&grafdat) != 0) {        /* The ghost edge array is not what is tested */
    SCOTCH_errorPrint ("main: cannot compute ghost edge array");
    exit (EXIT_FAILURE);
  }
  SCOTCH_dgraphData (&grafdat, &baseval, NULL, &vertlocnbr, NULL, &vertgstnbr, NULL, NULL, NULL, NULL,
                     NULL, &edgelocnbr, NULL, &edgeloctab, &edgegsttab, NULL, NULL);

  if (MPI_Scan (&vertlocnbr, &vertlocadj, 1, SCOTCH_NUM_MPI, MPI_SUM, MPI_COMM_WORLD) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot communicate (1)");
    exit (EXIT_FAILURE);
  }
  vertlocadj += baseval - vertlocnbr;

  if ((datagsttab = malloc ((vertgstnbr + 1) * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  for (failnum = 0; ; failnum ++) {
    for (vertlocnum = 0; vertlocnum < vertlocnbr; vertlocnum ++) /* Each vertex bears its global number */
      datagsttab[vertlocnum] = vertlocadj + vertlocnum;
    for ( ; vertlocnum < vertgstnbr; vertlocnum ++)
      datagsttab[vertlocnum] = -1;

    if (proclocnum == procfalnum)
      fiArm (failnum);
    o = SCOTCH_dgraphHalo (&grafdat, datagsttab, SCOTCH_NUM_MPI);
    reduloctab[0] = (proclocnum == procfalnum) ? fiDisarm () : 0; /* Whether an allocation failed           */
    reduloctab[1] = (o != 0) ? 1 : 0;             /* Number of processes on which the exchange failed */

    if (MPI_Allreduce (reduloctab, reduglbtab, 2, MPI_INT, MPI_SUM, MPI_COMM_WORLD) != MPI_SUCCESS) {
      SCOTCH_errorPrint ("main: cannot communicate (2)");
      exit (EXIT_FAILURE);
    }
    if (reduglbtab[0] == 0)                       /* No allocation left to fail */
      break;
    if (reduglbtab[1] != procglbnbr) {
      if (proclocnum == 0)
        SCOTCH_errorPrint ("main: failure of allocation %ld on process %d reported on %d of %d processes",
                           failnum, procfalnum, reduglbtab[1], procglbnbr);
      MPI_Finalize ();
      exit (EXIT_FAILURE);
    }
  }

  if (failnum < 1) {                              /* The send array, at least */
    SCOTCH_errorPrint ("main: no allocation was made to fail");
    exit (EXIT_FAILURE);
  }

  for (edgelocnum = 0; (o == 0) && (edgelocnum < edgelocnbr); edgelocnum ++) {
    if (datagsttab[edgegsttab[edgelocnum] - baseval] != edgeloctab[edgelocnum])
      o = 1;
  }
  reduloctab[0] = (o != 0) ? 1 : 0;
  if (MPI_Allreduce (reduloctab, reduglbtab, 1, MPI_INT, MPI_SUM, MPI_COMM_WORLD) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot communicate (3)");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[0] != 0) {
    if (o != 0)
      SCOTCH_errorPrint ("main: invalid halo exchange");
    MPI_Finalize ();
    exit (EXIT_FAILURE);
  }

  free (datagsttab);
  SCOTCH_dgraphExit (&grafdat);
  MPI_Comm_free (&proccomm);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
