/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test induces a distributed graph from the first half of the
**  local vertices of every process with SCOTCH_dgraphInducePart(),
**  while the preloaded allocation shim (fishim.c) makes one allocation
**  of that call fail on one process. Which allocation and which process
**  come from the environment of the shim (FI_NTH, FI_FROM, FI_RANK).
**
**  SCOTCH_dgraphInducePart() must return on every process, with the
**  same outcome: an error everywhere, or, when the routine can do
**  without the memory it asked for, a consistent induced graph
**  everywhere. A process that waits forever for the others makes the
**  test time out.
**
**  Usage: test_scotch_dgraph_induce_alloc graph_file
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
  int                 proclocnum;
  SCOTCH_Dgraph       orggrafdat;
  SCOTCH_Dgraph       indgrafdat;
  SCOTCH_Num          orgvertlocnbr;
  SCOTCH_Num          orgvertlocnum;
  SCOTCH_Num *        orgpartloctab;
  SCOTCH_Num          indvertlocnbr;
  SCOTCH_Num          indedgelocnbr;
  SCOTCH_Num *        indedgeloctab;
  FILE *              fileptr;
  int                 reduloctab[3];
  int                 reduglbtab[3];
  int                 thrdprolvl;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }
  if (fiLoaded () == 0) {                         /* No allocation can fail without the shim */
    MPI_Finalize ();
    exit (77);
  }

  MPI_Comm_rank (MPI_COMM_WORLD, &proclocnum);
  if (MPI_Comm_dup (MPI_COMM_WORLD, &proccomm) != MPI_SUCCESS) { /* Graphs do not share the communicator of the test */
    SCOTCH_errorPrint ("main: cannot duplicate communicator");
    exit (EXIT_FAILURE);
  }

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
  if (SCOTCH_dgraphGhst (&orggrafdat) != 0) {     /* So that it is not computed by the call under test */
    SCOTCH_errorPrint ("main: cannot compute ghost edge array");
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphData (&orggrafdat, NULL, NULL, &orgvertlocnbr, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);

  if ((orgpartloctab = malloc ((orgvertlocnbr + 1) * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  indvertlocnbr = (orgvertlocnbr + 1) / 2;        /* Keep the first half of the local vertices */
  for (orgvertlocnum = 0; orgvertlocnum < orgvertlocnbr; orgvertlocnum ++)
    orgpartloctab[orgvertlocnum] = (orgvertlocnum < indvertlocnbr) ? 1 : 0;

  if (SCOTCH_dgraphInit (&indgrafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph (2)");
    exit (EXIT_FAILURE);
  }

  fiArm (-1);                                     /* The allocation and the process of the environment */
  o = SCOTCH_dgraphInducePart (&orggrafdat, orgpartloctab, 1, indvertlocnbr, &indgrafdat);
  reduloctab[0] = fiDisarm ();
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
    SCOTCH_errorPrint ("main: SCOTCH_dgraphInducePart failed on some processes only");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[2] != 0) {                       /* Routine went on without the memory it asked for */
    SCOTCH_dgraphData (&indgrafdat, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &indedgelocnbr, NULL, &indedgeloctab, NULL, NULL, NULL);
    if ((indedgelocnbr > 0) && (indedgeloctab == NULL)) {
      SCOTCH_errorPrint ("main: induced graph has %d local edges and no edge array", (int) indedgelocnbr);
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_dgraphCheck (&indgrafdat) != 0) {
      SCOTCH_errorPrint ("main: invalid induced graph");
      exit (EXIT_FAILURE);
    }
  }

  SCOTCH_dgraphExit (&indgrafdat);
  SCOTCH_dgraphExit (&orggrafdat);
  free (orgpartloctab);
  MPI_Comm_free (&proccomm);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
