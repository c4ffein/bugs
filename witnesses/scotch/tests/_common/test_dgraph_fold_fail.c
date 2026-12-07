/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test folds a distributed graph onto one half of the processes,
**  with dgraphFold() or, for a distributed halo graph, hdgraphFold(),
**  while the preloaded allocation shim (fishim.c) makes one memory
**  allocation of the fold fail on one process.
**
**  A fold that fails on one process must fail on all of them: every
**  process returns, and every process returns an error. A process that
**  waits forever for a peer which gave up makes the test time out; a
**  process which frees the half-built folded graph wrongly crashes.
**
**  Usage: test_dgraph_fold_fail dgraph|hdgraph partval baseval graph_file
**    with, in the environment, FI_NTH (the allocation that fails),
**    FI_RANK (the process on which it fails) and possibly FI_FROM
**    (the routine whose allocations are counted).
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/dgraph.h"
#include "../libscotch/hdgraph.h"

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
  SCOTCH_Dgraph       orggrafdat;
  Dgraph *            orggrafptr;
  Hdgraph             orghgrfdat;
  Dgraph              fldgrafdat;
  Hdgraph             fldhgrfdat;
  FILE *              fileptr;
  int                 halfval;                    /* Whether a halo graph is folded */
  int                 partval;
  SCOTCH_Num          baseval;
  int                 reduloctab[2];
  int                 reduglbtab[2];
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if ((argc != 5) ||
      ((strcmp (argv[1], "dgraph") != 0) && (strcmp (argv[1], "hdgraph") != 0))) {
    SCOTCH_errorPrint ("usage: %s dgraph|hdgraph partval baseval graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }
  halfval = (strcmp (argv[1], "hdgraph") == 0);
  partval = atoi (argv[2]);
  baseval = (SCOTCH_Num) atoi (argv[3]);

  if (fiLoaded () == 0) {                         /* No allocation can fail without the shim */
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    MPI_Finalize ();
    exit (77);
  }

  if (MPI_Comm_dup (MPI_COMM_WORLD, &proccomm) != MPI_SUCCESS) { /* Graph has its own communicator: a process which returns   */
    SCOTCH_errorPrint ("main: cannot duplicate communicator"); /* alone must not disturb the communications of the others */
    exit (EXIT_FAILURE);
  }
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  if (SCOTCH_dgraphInit (&orggrafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  fileptr = NULL;
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[4], "r")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open graph file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphLoad (&orggrafdat, fileptr, baseval, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  if (fileptr != NULL)
    fclose (fileptr);
  if (SCOTCH_dgraphGhst (&orggrafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot compute ghost edge array");
    exit (EXIT_FAILURE);
  }
  orggrafptr = (Dgraph *) &orggrafdat;

  if (halfval != 0) {                             /* Halo graph without halo, as built by SCOTCH_dgraphOrderCompute() */
    orghgrfdat.s            = *orggrafptr;
    orghgrfdat.s.flagval   &= ~DGRAPHFREEALL;     /* Arrays belong to the original graph */
    orghgrfdat.s.edloloctax = NULL;
    orghgrfdat.s.vlblloctax = NULL;
    orghgrfdat.vhallocnbr   = 0;
    orghgrfdat.vhndloctax   = orghgrfdat.s.vendloctax;
    orghgrfdat.ehallocnbr   = 0;
    orghgrfdat.levlnum      = 0;
    orghgrfdat.contptr      = NULL;
  }

  fiArm (-1);                                     /* Allocation of FI_NTH fails on process of FI_RANK */
  o = (halfval != 0)
      ? hdgraphFold (&orghgrfdat, partval, &fldhgrfdat)
      : dgraphFold  (orggrafptr,  partval, &fldgrafdat, NULL, NULL, MPI_INT);
  reduloctab[0] = fiDisarm ();
  reduloctab[1] = (o != 0) ? 1 : 0;

  if (MPI_Allreduce (reduloctab, reduglbtab, 2, MPI_INT, MPI_SUM, MPI_COMM_WORLD) != MPI_SUCCESS) { /* Processes meet again, if all of them returned */
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[0] == 0) {                       /* Allocation to fail does not exist: nothing was tested */
    SCOTCH_errorPrint ("main: no allocation failed");
    MPI_Finalize ();
    exit (77);
  }
  if (reduglbtab[1] != procglbnbr) {
    SCOTCH_errorPrint ("main: fold failed on %d of %d processes only", reduglbtab[1], procglbnbr);
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphExit (&orggrafdat);                /* A failed fold leaves no folded graph to free */

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
