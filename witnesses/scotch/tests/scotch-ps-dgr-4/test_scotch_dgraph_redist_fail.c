/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test redistributes a distributed graph with
**  SCOTCH_dgraphRedist(), every process sending its vertices to all
**  the processes in turn, while the preloaded allocation shim
**  (fishim.c) makes one memory allocation of the redistribution fail
**  on one process.
**
**  A redistribution that fails on one process must fail on all of
**  them: every process returns, and every process returns an error.
**
**  Usage: test_scotch_dgraph_redist_fail graph_file
**    with, in the environment, FI_NTH (the allocation that fails),
**    FI_RANK (the process on which it fails) and possibly FI_FROM
**    (the routine whose allocations are counted).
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
  SCOTCH_Dgraph       orggrafdat;
  SCOTCH_Dgraph       redgrafdat;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num *        partloctab;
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

  if (MPI_Comm_dup (MPI_COMM_WORLD, &proccomm) != MPI_SUCCESS) { /* Graph has its own communicator: a process which returns   */
    SCOTCH_errorPrint ("main: cannot duplicate communicator"); /* alone must not disturb the communications of the others */
    exit (EXIT_FAILURE);
  }
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  if (SCOTCH_dgraphInit (&orggrafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph (1)");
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
  if (SCOTCH_dgraphGhst (&orggrafdat) != 0) {     /* So that the redistribution does not have to compute it */
    SCOTCH_errorPrint ("main: cannot compute ghost edge array");
    exit (EXIT_FAILURE);
  }
  SCOTCH_dgraphData (&orggrafdat, NULL, NULL, &vertlocnbr, NULL, NULL, NULL, NULL, NULL, NULL,
                     NULL, NULL, NULL, NULL, NULL, NULL, NULL);

  if ((partloctab = malloc ((vertlocnbr + 1) * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertlocnum = 0; vertlocnum < vertlocnbr; vertlocnum ++)
    partloctab[vertlocnum] = (SCOTCH_Num) ((proclocnum + vertlocnum) % procglbnbr);

  if (SCOTCH_dgraphInit (&redgrafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph (2)");
    exit (EXIT_FAILURE);
  }

  fiArm (-1);                                     /* Allocation of FI_NTH fails on process of FI_RANK */
  o = SCOTCH_dgraphRedist (&orggrafdat, partloctab, NULL, 0, 0, &redgrafdat);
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
    SCOTCH_errorPrint ("main: redistribution failed on %d of %d processes only", reduglbtab[1], procglbnbr);
    exit (EXIT_FAILURE);
  }

  free (partloctab);
  SCOTCH_dgraphExit (&orggrafdat);                /* Graph of a failed redistribution is left as it is */

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
