/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test makes every memory allocation that SCOTCH_dgraphLoad()
**  performs on one process fail in turn, while this process receives
**  its part of a centralized graph read by process 0.  It checks that
**  each failure is reported on every process, that the loader leaves
**  no message pending on the communicator of the graph, and that the
**  graph can be loaded on this communicator afterwards.
**
**  Usage: test_scotch_dgraph_load_alloc graph_file failing_process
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
  MPI_Comm            proccomm;
  int                 procglbnbr;
  int                 proclocnum;
  int                 procfalnum;                 /* Process the allocations of which fail */
  SCOTCH_Dgraph       grafdat;
  FILE *              fileptr;
  int                 thrdprolvl;
  long                failnum;
  int                 reduloctab[2];
  int                 reduglbtab[2];
  MPI_Status          statdat;
  int                 flagval;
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
  if ((procfalnum < 1) || (procfalnum >= procglbnbr)) { /* Process 0 reads the file */
    SCOTCH_errorPrint ("main: invalid failing process number");
    exit (EXIT_FAILURE);
  }

  if (MPI_Comm_dup (MPI_COMM_WORLD, &proccomm) != MPI_SUCCESS) { /* What the loader leaves on its communicator is looked for there */
    SCOTCH_errorPrint ("main: cannot duplicate communicator");
    exit (EXIT_FAILURE);
  }

  for (failnum = 0; ; failnum ++) {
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

    if (proclocnum == procfalnum)
      fiArm (failnum);
    o = SCOTCH_dgraphLoad (&grafdat, fileptr, -1, 0);
    reduloctab[0] = (proclocnum == procfalnum) ? fiDisarm () : 0; /* Whether an allocation failed        */
    reduloctab[1] = (o != 0) ? 1 : 0;             /* Number of processes on which the load failed */

    if (fileptr != NULL)
      fclose (fileptr);

    if (MPI_Allreduce (reduloctab, reduglbtab, 2, MPI_INT, MPI_SUM, MPI_COMM_WORLD) != MPI_SUCCESS) {
      SCOTCH_errorPrint ("main: cannot communicate (1)");
      exit (EXIT_FAILURE);
    }

    if (reduglbtab[0] == 0) {                     /* No allocation left to fail */
      if (reduglbtab[1] != 0) {
        if (proclocnum == 0)
          SCOTCH_errorPrint ("main: cannot load graph");
        MPI_Finalize ();
        exit (EXIT_FAILURE);
      }
      SCOTCH_dgraphExit (&grafdat);
      break;
    }

    if (reduglbtab[1] != procglbnbr) {
      if (proclocnum == 0)
        SCOTCH_errorPrint ("main: failure of allocation %ld on process %d reported on %d of %d processes",
                           failnum, procfalnum, reduglbtab[1], procglbnbr);
      MPI_Finalize ();
      exit (EXIT_FAILURE);
    }
    SCOTCH_dgraphExit (&grafdat);

    if (MPI_Barrier (MPI_COMM_WORLD) != MPI_SUCCESS) { /* All processes are out of the loader */
      SCOTCH_errorPrint ("main: cannot communicate (2)");
      exit (EXIT_FAILURE);
    }
    if (MPI_Iprobe (MPI_ANY_SOURCE, MPI_ANY_TAG, proccomm, &flagval, &statdat) != MPI_SUCCESS) {
      SCOTCH_errorPrint ("main: cannot communicate (3)");
      exit (EXIT_FAILURE);
    }
    reduloctab[0] = flagval;
    if (flagval != 0)
      SCOTCH_errorPrint ("main: after the failure of allocation %ld on process %d, the loader left a message of process %d pending (tag %d)",
                         failnum, procfalnum, statdat.MPI_SOURCE, statdat.MPI_TAG);
    if (MPI_Allreduce (reduloctab, reduglbtab, 1, MPI_INT, MPI_SUM, MPI_COMM_WORLD) != MPI_SUCCESS) {
      SCOTCH_errorPrint ("main: cannot communicate (4)");
      exit (EXIT_FAILURE);
    }
    if (reduglbtab[0] != 0) {
      MPI_Finalize ();
      exit (EXIT_FAILURE);
    }
  }                                               /* The next load takes place on the same communicator */

  if (failnum < 2) {                              /* The vertex and edge arrays of the process, at least */
    SCOTCH_errorPrint ("main: only %ld allocations were made to fail", failnum);
    exit (EXIT_FAILURE);
  }

  MPI_Comm_free (&proccomm);
  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
