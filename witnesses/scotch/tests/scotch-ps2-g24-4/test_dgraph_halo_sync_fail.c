/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test exchanges the halo of a distributed graph with
**  dgraphHaloSync(), while the preloaded allocation shim (fishim.c)
**  makes the allocation of the communication arrays of the exchange
**  fail on one process.
**
**  An exchange that fails on one process must fail on all of them: a
**  process that waits forever for the data of a peer which gave up
**  makes the test time out. The graph has a communicator of its own:
**  the processes that returned meet on MPI_COMM_WORLD, where no process
**  that is still in the library can answer them.
**
**  Usage: test_dgraph_halo_sync_fail graph_file
**    with, in the environment, FI_NTH (the allocation that fails) and
**    FI_RANK (the process on which it fails).
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/dgraph.h"
#include "../libscotch/dgraph_halo.h"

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
  SCOTCH_Dgraph       grafdat;
  Dgraph *            grafptr;
  Gnum *              attrgsttab;                 /* A value per local vertex, and room for those of the ghost vertices */
  Gnum                vertlocnum;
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

  if (MPI_Comm_dup (MPI_COMM_WORLD, &proccomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot duplicate communicator");
    exit (EXIT_FAILURE);
  }
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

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
  if (SCOTCH_dgraphGhst (&grafdat) != 0) {        /* So that the exchange has nothing else to allocate than its own arrays */
    SCOTCH_errorPrint ("main: cannot compute ghost edge array");
    exit (EXIT_FAILURE);
  }
  grafptr = (Dgraph *) &grafdat;

  if ((attrgsttab = malloc ((grafptr->vertgstnbr + 1) * sizeof (Gnum))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertlocnum = 0; vertlocnum < grafptr->vertlocnbr; vertlocnum ++)
    attrgsttab[vertlocnum] = (Gnum) proclocnum;

  fiArm (-1);                                     /* Allocation of FI_NTH fails on process of FI_RANK */
  o = dgraphHaloSync (grafptr, attrgsttab, GNUM_MPI);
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
    SCOTCH_errorPrint ("main: halo exchange failed on %d of %d processes only", reduglbtab[1], procglbnbr);
    exit (EXIT_FAILURE);
  }

  free (attrgsttab);
  SCOTCH_dgraphExit (&grafdat);
  MPI_Comm_free     (&proccomm);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
