/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a distributed ring graph with SCOTCH_dgraphBuild(),
**  each process holding four consecutive vertices, while the preloaded
**  allocation shim (fishim.c) makes every allocation of that call fail
**  in turn on one process.
**
**  After each failure, SCOTCH_dgraphBuild() must have returned on every
**  process, with an error everywhere. A process that waits forever for
**  the others makes the test time out.
**
**  Usage: test_scotch_dgraph_build_alloc failing_process [label]
**    label : vertices bear labels, by which edge ends are given, so
**            that the build has them translated into vertex numbers
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ptscotch.h"
#include "../_common/fishim.h"

#define BASEVAL                     1
#define VERTLOCNBR                  4
#define EDGELOCNBR                  (2 * VERTLOCNBR)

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
  SCOTCH_Num          vertglbnbr;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num          vertloctab[VERTLOCNBR + 1];
  SCOTCH_Num          vlblloctab[VERTLOCNBR];
  SCOTCH_Num          edgeloctab[EDGELOCNBR];
  long                failnum;
  int                 lablval;
  int                 reduloctab[3];
  int                 reduglbtab[3];
  int                 thrdprolvl;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if (((argc != 2) && (argc != 3)) ||
      ((argc == 3) && (strcmp (argv[2], "label") != 0))) {
    SCOTCH_errorPrint ("usage: %s failing_process [label]", argv[0]);
    exit (EXIT_FAILURE);
  }
  procfainum = atoi (argv[1]);
  lablval    = (argc == 3);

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
  if (procfainum >= procglbnbr) {
    SCOTCH_errorPrint ("main: invalid failing process");
    exit (EXIT_FAILURE);
  }

  vertglbnbr = VERTLOCNBR * procglbnbr;
  for (failnum = 0; ; failnum ++) {
    for (vertlocnum = 0; vertlocnum < VERTLOCNBR; vertlocnum ++) { /* Labeled build writes into edge array: fill it every time */
      SCOTCH_Num          vertglbnum;             /* Un-based global indices of vertex and of its two neighbors */
      SCOTCH_Num          vertglbprv;
      SCOTCH_Num          vertglbnxt;

      vertglbnum = VERTLOCNBR * proclocnum + vertlocnum;
      vertglbprv = (vertglbnum + vertglbnbr - 1) % vertglbnbr;
      vertglbnxt = (vertglbnum + 1) % vertglbnbr;
      vertloctab[vertlocnum] = BASEVAL + 2 * vertlocnum;
      vlblloctab[vertlocnum] = 10 * (vertglbnbr - vertglbnum); /* Labels are not in the order of vertices */
      edgeloctab[2 * vertlocnum]     = (lablval != 0) ? (10 * (vertglbnbr - vertglbprv)) : (BASEVAL + vertglbprv);
      edgeloctab[2 * vertlocnum + 1] = (lablval != 0) ? (10 * (vertglbnbr - vertglbnxt)) : (BASEVAL + vertglbnxt);
    }
    vertloctab[VERTLOCNBR] = BASEVAL + EDGELOCNBR;

    if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize graph");
      exit (EXIT_FAILURE);
    }

    if (proclocnum == procfainum)
      fiArm (failnum);
    o = SCOTCH_dgraphBuild (&grafdat, BASEVAL, VERTLOCNBR, VERTLOCNBR, vertloctab, NULL, NULL, (lablval != 0) ? vlblloctab : NULL,
                            EDGELOCNBR, EDGELOCNBR, edgeloctab, NULL, NULL);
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

    SCOTCH_dgraphExit (&grafdat);
  }
  if (failnum < 1) {                              /* The private arrays of the graph, at least */
    SCOTCH_errorPrint ("main: no allocation was made to fail");
    exit (EXIT_FAILURE);
  }

  MPI_Comm_free (&proccomm);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
