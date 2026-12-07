/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls dgraphBand(), the routine that builds the band
**  graphs of the parallel bipartitioning and separation methods, on
**  a path distributed across the processes, while the preloaded
**  allocation shim (fishim.c) makes one memory allocation of the
**  library fail on one process, chosen by the environment (FI_RANK,
**  FI_NTH, FI_FROM).
**
**  dgraphBand() must return on every process, with an error on all
**  of them or on none, in which case the band graph is consistent.
**
**  Usage: test_dgraph_band_alloc baseval vertnbr
**    baseval : base value of the graph
**    vertnbr : number of vertices per process
*/

#include <mpi.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/context.h"
#include "../libscotch/graph.h"
#include "../libscotch/dgraph.h"

#include "ptscotch.h"
#include "../_common/fishim.h"
#include "../_common/test_dgraph_chain.h"

#define DISTVAL                     2             /* Width of the band */

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;                   /* Communicator of the graph: not the one of the checks */
  int                 thrdprolvl;
  SCOTCH_Dgraph       grafdat;
  Dgraph *            grafptr;
  Dgraph              bandgrafdat;
  Context             contdat;
  SCOTCH_Num *        vertloctab;
  SCOTCH_Num *        edgeloctab;
  Gnum *              fronloctab;
  GraphPart *         partgsttab;
  Gnum *              bandfronloctab;
  GraphPart *         bandpartgsttax;
  Gnum                bandvertlvlnum;
  Gnum                bandvertlocnbr1;
  Gnum                bandvertlocancadj;
  int                 reduloctab[3];
  int                 reduglbtab[3];
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s baseval vertnbr", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (fiLoaded () == 0) {                         /* No allocation can fail without the shim */
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    MPI_Finalize ();
    exit (77);
  }

  if (MPI_Comm_dup (MPI_COMM_WORLD, &proccomm) != MPI_SUCCESS) { /* The checks never interfere with the communication of the library */
    SCOTCH_errorPrint ("main: cannot duplicate communicator");
    exit (EXIT_FAILURE);
  }

  contextInit (&contdat);
  if ((contextOptionsInit (&contdat) != 0) ||
      (contextCommit      (&contdat) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (testDgraphChainBuild (&grafdat, proccomm, "path", (SCOTCH_Num) atol (argv[1]), (SCOTCH_Num) atol (argv[2]), 0, &vertloctab, &edgeloctab) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphGhst (&grafdat) != 0) {        /* So that the routine does not compute it itself */
    SCOTCH_errorPrint ("main: cannot compute ghost edge array");
    exit (EXIT_FAILURE);
  }
  grafptr = (Dgraph *) &grafdat;

  if (((fronloctab = memAlloc ((grafptr->vertlocnbr + 1) * sizeof (Gnum)))      == NULL) || /* Frontier array is re-used as queue array */
      ((partgsttab = memAlloc ((grafptr->vertgstnbr + 1) * sizeof (GraphPart))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  memSet (partgsttab, 0, grafptr->vertgstnbr * sizeof (GraphPart)); /* All vertices in part 0   */
  partgsttab[0] = 2;                              /* Save for the first local one, the frontier */
  fronloctab[0] = grafptr->baseval;

  fiArm (-1);
  o = dgraphBand (grafptr, 1, fronloctab, partgsttab - grafptr->baseval, grafptr->vertlocnbr, 0, DISTVAL,
                  &bandgrafdat, &bandfronloctab, &bandpartgsttax, &bandvertlvlnum, &bandvertlocnbr1, &bandvertlocancadj, &contdat);
  reduloctab[0] = fiDisarm ();                    /* Whether an allocation failed on this process */
  reduloctab[1] = (o != 0) ? 1 : 0;
  reduloctab[2] = (o == 0) ? 1 : 0;

  if (MPI_Allreduce (reduloctab, reduglbtab, 3, MPI_INT, MPI_MAX, MPI_COMM_WORLD) != MPI_SUCCESS) { /* Processes meet again, if all of them returned */
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[0] == 0) {                       /* Allocation to fail no longer exists: nothing was tested */
    SCOTCH_errorPrint ("main: no allocation failed");
    MPI_Finalize ();
    exit (77);
  }
  if ((reduglbtab[1] != 0) && (reduglbtab[2] != 0)) {
    SCOTCH_errorPrint ("main: dgraphBand returned %d here: an error on some processes and none on others", o);
    exit (EXIT_FAILURE);
  }

  if (o == 0) {                                   /* The failure did no harm: the result must be right */
    if (dgraphCheck (&bandgrafdat) != 0) {
      SCOTCH_errorPrint ("main: invalid band graph");
      exit (EXIT_FAILURE);
    }
    memFree    (bandpartgsttax + bandgrafdat.baseval);
    memFree    (bandfronloctab);
    dgraphExit (&bandgrafdat);
  }

  memFree (partgsttab);
  memFree (fronloctab);
  SCOTCH_dgraphExit (&grafdat);
  free (edgeloctab);
  free (vertloctab);
  contextExit (&contdat);

  MPI_Comm_free (&proccomm);
  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
