/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test bipartitions a distributed active graph with
**  bdgraphBipartSt(), while the preloaded allocation shim (fishim.c)
**  makes one memory allocation of the strategy fail on one process.
**
**  A bipartitioning that fails on one process must fail on all of
**  them: every process returns, and all of them return the same thing.
**  A process that waits forever for a peer which gave up makes the test
**  time out. A process which could not allocate the part array of the
**  active graph must leave it null, not a null pointer moved by the
**  base value, which bdgraphExit() and the next method would take for
**  an allocated array.
**
**  Usage: test_bdgraph_bipart_alloc baseval graph_file strategy
**    with, in the environment, FI_NTH (the allocation that fails),
**    FI_RANK (the process on which it fails) and FI_FROM (the routine
**    whose allocations are counted).
*/

#include <mpi.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/context.h"
#include "../libscotch/parser.h"
#include "../libscotch/arch.h"
#include "../libscotch/dgraph.h"
#include "../libscotch/dmapping.h"
#include "../libscotch/bdgraph.h"
#include "../libscotch/bdgraph_bipart_st.h"

#include "ptscotch.h"
#include "../_common/fishim.h"

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  MPI_Comm            chekcomm;                   /* Communicator of the test, for processes to meet after the call */
  int                 procglbnbr;
  int                 proclocnum;
  SCOTCH_Dgraph       orggrafdat;
  SCOTCH_Arch         archdat;
  ArchDom             domnorg;
  ArchDom             domnsubtab[2];
  Bdgraph             actgrafdat;
  Context             contdat;
  Strat *             straptr;
  FILE *              fileptr;
  SCOTCH_Num          baseval;
  int                 reduloctab[3];
  int                 reduglbtab[3];
  int                 o;
#ifdef SCOTCH_PTHREAD
  int                 thrdreqlvl;
  int                 thrdprolvl;
#endif /* SCOTCH_PTHREAD */

  SCOTCH_errorProg (argv[0]);

#ifdef SCOTCH_PTHREAD
  thrdreqlvl = MPI_THREAD_MULTIPLE;
  if (MPI_Init_thread (&argc, &argv, thrdreqlvl, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize (1)");
    exit (EXIT_FAILURE);
  }
#else /* SCOTCH_PTHREAD */
  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize (2)");
    exit (EXIT_FAILURE);
  }
#endif /* SCOTCH_PTHREAD */

  if (argc != 4) {
    SCOTCH_errorPrint ("usage: %s baseval graph_file strategy", argv[0]);
    exit (EXIT_FAILURE);
  }
  baseval = (SCOTCH_Num) atoi (argv[1]);

  if (fiLoaded () == 0) {                         /* No allocation can fail without the shim */
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    MPI_Finalize ();
    exit (77);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);
  if (MPI_Comm_dup (proccomm, &chekcomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot duplicate communicator");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_dgraphInit (&orggrafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  fileptr = NULL;                                 /* Centralized graph file is read by the root process */
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[2], "r")) == NULL)) {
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

  contextInit        (&contdat);
  contextOptionsInit (&contdat);
  if (contextCommit (&contdat) != 0) {
    SCOTCH_errorPrint ("main: cannot commit context");
    exit (EXIT_FAILURE);
  }

  SCOTCH_archInit  (&archdat);                    /* Two subdomains of same weight */
  SCOTCH_archCmplt (&archdat, 2);
  archDomFrst ((Arch *) &archdat, &domnorg);
  if (archDomBipart ((Arch *) &archdat, &domnorg, &domnsubtab[0], &domnsubtab[1]) != 0) {
    SCOTCH_errorPrint ("main: cannot bipartition domain");
    exit (EXIT_FAILURE);
  }

  if (bdgraphInit (&actgrafdat, (Dgraph *) &orggrafdat, NULL, (Arch *) &archdat, domnsubtab) != 0) { /* All vertices in part 0, no part array yet */
    SCOTCH_errorPrint ("main: cannot initialize active graph");
    exit (EXIT_FAILURE);
  }
  actgrafdat.contptr = &contdat;

  if ((straptr = stratInit (&bdgraphbipartststratab, argv[3])) == NULL) {
    SCOTCH_errorPrint ("main: invalid bipartitioning strategy");
    exit (EXIT_FAILURE);
  }

  fiArm (-1);                                     /* Allocation of FI_NTH fails on process of FI_RANK */
  o = bdgraphBipartSt (&actgrafdat, straptr);
  reduloctab[0] = fiDisarm ();
  reduloctab[1] = (o != 0) ? 1 : 0;
  reduloctab[2] = 0;
  if ((actgrafdat.partgsttax != NULL) &&          /* If part array is what basing a null pointer gives */
      ((uintptr_t) actgrafdat.partgsttax == (uintptr_t) 0 - (uintptr_t) actgrafdat.s.baseval * sizeof (GraphPart))) {
    SCOTCH_errorPrint ("main: part array of active graph could not be allocated, yet it is not null but %p", (void *) actgrafdat.partgsttax);
    reduloctab[2] = 1;
  }

  if (MPI_Allreduce (reduloctab, reduglbtab, 3, MPI_INT, MPI_SUM, chekcomm) != MPI_SUCCESS) { /* Processes meet again, if all of them returned */
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[0] == 0) {                       /* Allocation to fail does not exist: nothing was tested */
    SCOTCH_errorPrint ("main: no allocation failed");
    MPI_Finalize ();
    exit (77);
  }
  if ((reduglbtab[1] != 0) && (reduglbtab[1] != procglbnbr)) {
    SCOTCH_errorPrint ("main: bipartitioning failed on %d of %d processes only", reduglbtab[1], procglbnbr);
    MPI_Finalize ();
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[2] != 0) {                       /* Message already printed by the process concerned */
    MPI_Finalize ();
    exit (EXIT_FAILURE);
  }

  stratExit          (straptr);
  bdgraphExit        (&actgrafdat);
  SCOTCH_archExit    (&archdat);
  SCOTCH_dgraphExit  (&orggrafdat);
  contextExit        (&contdat);

  MPI_Comm_free (&chekcomm);
  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
