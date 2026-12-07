/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a distributed 4 x 4 x 2 grid graph with
**  SCOTCH_dgraphBuildGrid3D(), while the preloaded allocation shim
**  (fishim.c) makes every allocation of that call fail in turn on one
**  process.
**
**  After each failure, SCOTCH_dgraphBuildGrid3D() must have returned on
**  every process, with an error everywhere, and the graph must be freed
**  without harm. A process that waits forever for the others makes the
**  test time out.
**
**  Usage: test_scotch_dgraph_build_grid3d_alloc failing_process incrval
**    incrval : distance in the grid between two consecutive vertices
**              of a process. When it is not 1, vertices bear labels,
**              which the build translates into vertex numbers
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

#include "ptscotch.h"
#include "../_common/fishim.h"

#define BASEVAL                     1
#define DIMXVAL                     4
#define DIMYVAL                     4
#define DIMZVAL                     2

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 procglbnbr;
  int                 proclocnum;
  int                 procfainum;                 /* Process on which allocations fail */
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Num          incrval;
  long                failnum;
  int                 reduloctab[3];
  int                 reduglbtab[3];
  int                 thrdprolvl;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s failing_process incrval", argv[0]);
    exit (EXIT_FAILURE);
  }
  procfainum = atoi (argv[1]);
  incrval    = (SCOTCH_Num) atoi (argv[2]);

  if (fiLoaded () == 0) {                         /* No allocation can fail without the shim */
    MPI_Finalize ();
    exit (77);
  }

  MPI_Comm_size (MPI_COMM_WORLD, &procglbnbr);
  MPI_Comm_rank (MPI_COMM_WORLD, &proclocnum);
  if (MPI_Comm_dup (MPI_COMM_WORLD, &proccomm) != MPI_SUCCESS) { /* Graph does not share the communicator of the test */
    SCOTCH_errorPrint ("main: cannot duplicate communicator");
    exit (EXIT_FAILURE);
  }
  if ((procfainum >= procglbnbr) || (incrval < 1)) {
    SCOTCH_errorPrint ("main: invalid parameters");
    exit (EXIT_FAILURE);
  }

  for (failnum = 0; ; failnum ++) {
    if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize graph");
      exit (EXIT_FAILURE);
    }

    if (proclocnum == procfainum)
      fiArm (failnum);
    o = SCOTCH_dgraphBuildGrid3D (&grafdat, BASEVAL, DIMXVAL, DIMYVAL, DIMZVAL, incrval, 0);
    reduloctab[0] = (proclocnum == procfainum) ? fiDisarm () : 0;
    reduloctab[1] = (o != 0) ? 1 : 0;
    reduloctab[2] = (o == 0) ? 1 : 0;
    if (MPI_Allreduce (reduloctab, reduglbtab, 3, MPI_INT, MPI_MAX, MPI_COMM_WORLD) != MPI_SUCCESS) { /* Processes meet again, if all of them returned */
      SCOTCH_errorPrint ("main: communication error");
      exit (EXIT_FAILURE);
    }
    if (reduglbtab[0] == 0) {                     /* No allocation left to fail */
      if ((reduglbtab[1] != 0) || (SCOTCH_dgraphCheck (&grafdat) != 0)) {
        SCOTCH_errorPrint ("main: cannot build graph");
        exit (EXIT_FAILURE);
      }
      SCOTCH_dgraphExit (&grafdat);
      break;
    }
    if (reduglbtab[2] != 0) {
      SCOTCH_errorPrint ("main: failure of allocation %ld of process %d not reported on every process", failnum, procfainum);
      exit (EXIT_FAILURE);
    }

    SCOTCH_dgraphExit (&grafdat);                 /* A graph that was not built can still be freed */
  }
  if (failnum < 3) {                              /* The two array groups of the grid and the private arrays of the graph, at least */
    SCOTCH_errorPrint ("main: only %ld allocations were made to fail", failnum);
    exit (EXIT_FAILURE);
  }

  MPI_Comm_free (&proccomm);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
