/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test maps a distributed graph onto a complete graph of the
**  given number of vertices with SCOTCH_dgraphMap() and the default
**  strategy, while the preloaded allocation shim (fishim.c) makes one
**  memory allocation of the computation fail on one process. MPI is
**  initialized without thread support, so that the two parts of a
**  bipartition are folded in sequence and the allocations of a process
**  always come in the same order. The graph has a communicator of its
**  own: the processes that returned meet on MPI_COMM_WORLD, where no
**  process that is still in the library can answer them.
**
**  What is checked depends on the third argument:
**    status  every process returns, and all of them return the same
**            value: either the computation fails on all of them, or
**            the failure could be coped with and every vertex is
**            mapped onto a vertex of the target;
**    free    the strategy, the target and the graph are freed, and
**            that is all: the test is for LeakSanitizer, which then
**            reports what the failed computation left allocated. The
**            values that the processes return are not looked at.
**
**  Usage: test_scotch_dgraph_map_fail graph_file part_nbr status|free
**    with, in the environment, FI_NTH (the allocation that fails),
**    FI_RANK (the process on which it fails) and possibly FI_FROM or
**    FI_FOR (the routine whose allocations are counted).
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ptscotch.h"
#include "../_common/fishim.h"

#define CHECKSTATUS                 0
#define CHECKFREE                   1

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 procglbnbr;
  int                 proclocnum;
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Arch         archdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          partnbr;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num *        partloctab;
  FILE *              fileptr;
  int                 chekval;
  int                 reduloctab[3];
  int                 reduglbtab[3];
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {   /* No thread support: the two parts are processed in sequence */
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  chekval = -1;
  if (argc == 4) {
    if (strcmp (argv[3], "status") == 0)
      chekval = CHECKSTATUS;
    else if (strcmp (argv[3], "free") == 0)
      chekval = CHECKFREE;
  }
  if ((chekval < 0) || ((partnbr = (SCOTCH_Num) atoi (argv[2])) < 1)) {
    SCOTCH_errorPrint ("usage: %s graph_file part_nbr status|free", argv[0]);
    exit (EXIT_FAILURE);
  }
  if (fiLoaded () == 0) {                         /* No allocation can fail without the shim */
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    MPI_Finalize ();
    exit (77);
  }

  if (MPI_Comm_dup (MPI_COMM_WORLD, &proccomm) != MPI_SUCCESS) { /* Graph has a communicator of its own: a process that  */
    SCOTCH_errorPrint ("main: cannot duplicate communicator");   /* is still in the library cannot take a message of the */
    exit (EXIT_FAILURE);                                         /* test for one of the library                          */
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
  SCOTCH_dgraphSize (&grafdat, NULL, &vertlocnbr, NULL, NULL);

  if ((SCOTCH_archInit (&archdat) != 0) ||
      (SCOTCH_archCmplt (&archdat, partnbr) != 0)) {
    SCOTCH_errorPrint ("main: cannot build target architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if ((partloctab = malloc ((vertlocnbr + 1) * sizeof (SCOTCH_Num))) == NULL) { /* A process may hold no vertex */
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  memset (partloctab, ~0, vertlocnbr * sizeof (SCOTCH_Num)); /* No part yet */

  fiArm (-1);                                     /* Allocation of FI_NTH fails on process of FI_RANK */
  o = SCOTCH_dgraphMap (&grafdat, &archdat, &stradat, partloctab);
  reduloctab[0] = fiDisarm ();
  reduloctab[1] = (o != 0) ? 1 : 0;
  reduloctab[2] = 0;                              /* Number of local vertices that are not mapped */
  if (o == 0) {
    for (vertlocnum = 0; vertlocnum < vertlocnbr; vertlocnum ++) {
      if ((partloctab[vertlocnum] < 0) || (partloctab[vertlocnum] >= partnbr))
        reduloctab[2] ++;
    }
  }

  if (MPI_Allreduce (reduloctab, reduglbtab, 3, MPI_INT, MPI_SUM, MPI_COMM_WORLD) != MPI_SUCCESS) { /* Processes meet again, if all of them returned */
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[0] == 0) {                       /* Allocation to fail does not exist: nothing was tested */
    SCOTCH_errorPrint ("main: no allocation failed");
    MPI_Finalize ();
    exit (77);
  }

  if (chekval != CHECKFREE) {
    if ((reduglbtab[1] != 0) && (reduglbtab[1] != procglbnbr)) {
      SCOTCH_errorPrint ("main: mapping failed on %d of %d processes only", reduglbtab[1], procglbnbr);
      exit (EXIT_FAILURE);
    }
    if ((reduglbtab[1] == 0) && (reduglbtab[2] != 0)) {
      SCOTCH_errorPrint ("main: mapping succeeded on every process but %d vertices are not mapped", reduglbtab[2]);
      exit (EXIT_FAILURE);
    }
  }

  free (partloctab);
  SCOTCH_stratExit  (&stradat);
  SCOTCH_archExit   (&archdat);
  SCOTCH_dgraphExit (&grafdat);
  MPI_Comm_free     (&proccomm);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
