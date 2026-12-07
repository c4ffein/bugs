/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test gathers a distributed halo graph onto the first process
**  with hdgraphGather(), while the preloaded allocation shim (fishim.c)
**  makes one memory allocation of the routine fail on one process.
**
**  The routines that call hdgraphGather() give it a centralized graph
**  structure that they did not initialize: the test fills it with a
**  pattern, so that what the routine reads before writing it is not a
**  null pointer nor a zero base value by chance.
**
**  A gathering that fails on one process must fail on all of them, and
**  must free what it allocated, and nothing else.
**
**  Usage: test_hdgraph_gather_fail graph_file
**    with, in the environment, FI_NTH (the allocation that fails) and
**    FI_RANK (the process on which it fails).
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/graph.h"
#include "../libscotch/hgraph.h"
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
  Hdgraph             orghgrfdat;                 /* Distributed halo graph   */
  Hgraph              cgrfdat;                    /* Centralized halo graph   */
  FILE *              fileptr;
  int                 reduloctab[2];
  int                 reduglbtab[2];
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }
  if (fiLoaded () == 0) {                         /* No allocation can fail without the shim */
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    MPI_Finalize ();
    exit (77);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  if (SCOTCH_dgraphInit (&orggrafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  fileptr = NULL;
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[1], "r")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open graph file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphLoad (&orggrafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  if (fileptr != NULL)
    fclose (fileptr);
  if (SCOTCH_dgraphGhst (&orggrafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot compute ghost edge array");
    exit (EXIT_FAILURE);
  }

  orghgrfdat.s            = *((Dgraph *) &orggrafdat); /* Halo graph without halo, as built by SCOTCH_dgraphOrderCompute() */
  orghgrfdat.s.flagval   &= ~DGRAPHFREEALL;       /* Arrays belong to the original graph */
  orghgrfdat.s.edloloctax = NULL;
  orghgrfdat.s.vlblloctax = NULL;
  orghgrfdat.vhallocnbr   = 0;
  orghgrfdat.vhndloctax   = orghgrfdat.s.vendloctax;
  orghgrfdat.ehallocnbr   = 0;
  orghgrfdat.levlnum      = 0;
  orghgrfdat.contptr      = NULL;

  memset (&cgrfdat, 0x55, sizeof (Hgraph));       /* Centralized graph is not initialized by callers */

  fiArm (-1);                                     /* Allocation of FI_NTH fails on process of FI_RANK */
  o = hdgraphGather (&orghgrfdat, (proclocnum == 0) ? &cgrfdat : NULL);
  reduloctab[0] = fiDisarm ();
  reduloctab[1] = (o != 0) ? 1 : 0;

  if (MPI_Allreduce (reduloctab, reduglbtab, 2, MPI_INT, MPI_SUM, proccomm) != MPI_SUCCESS) { /* Processes meet again, if all of them returned */
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[0] == 0) {                       /* Allocation to fail does not exist: nothing was tested */
    SCOTCH_errorPrint ("main: no allocation failed");
    MPI_Finalize ();
    exit (77);
  }
  if (reduglbtab[1] != procglbnbr) {
    SCOTCH_errorPrint ("main: gathering failed on %d of %d processes only", reduglbtab[1], procglbnbr);
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphExit (&orggrafdat);                /* A failed gathering leaves no centralized graph to free */

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
