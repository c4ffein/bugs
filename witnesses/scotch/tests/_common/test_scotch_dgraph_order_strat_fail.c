/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test orders a distributed graph with SCOTCH_dgraphOrderCompute()
**  and the parallel ordering strategy given on the command line ("-":
**  the default strategy, which the routine then builds itself), while
**  the preloaded allocation shim (fishim.c) makes one memory allocation
**  of the computation fail on one process. MPI is initialized without
**  thread support, so that the separated parts are folded in sequence
**  and the allocations of a process always come in the same order. The
**  graph has a communicator of its own: the processes that returned
**  meet on MPI_COMM_WORLD, where no process that is still in the
**  library can answer them.
**
**  What is checked depends on the third argument:
**    status  every process returns, and all of them return the same
**            value: either the computation fails on all of them, or
**            the failure could be coped with and the ordering which is
**            returned is a permutation of the vertices;
**    save    the same, after which the ordering is saved with
**            SCOTCH_dgraphOrderSave(): every process must return from
**            it, with an error when the ordering could not be computed;
**    free    the ordering, the strategy and the graph are freed, and
**            that is all: the test is for LeakSanitizer, which then
**            reports what the failed computation left allocated. The
**            values that the processes return are not looked at.
**
**  Usage: test_scotch_dgraph_order_strat_fail graph_file strategy|- status|save|free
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
#define CHECKSAVE                   1
#define CHECKFREE                   2

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 procglbnbr;
  int                 proclocnum;
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Dordering    ordedat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertglbnbr;
  SCOTCH_Num          vertglbnum;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num *        permloctab;
  int *               flagloctab;                 /* Number of times each index is used, on this process */
  int *               flagglbtab;                 /* Number of times each index is used, on all of them  */
  FILE *              fileptr;
  int                 chekval;
  int                 reduloctab[2];
  int                 reduglbtab[2];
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
    else if (strcmp (argv[3], "save") == 0)
      chekval = CHECKSAVE;
    else if (strcmp (argv[3], "free") == 0)
      chekval = CHECKFREE;
  }
  if (chekval < 0) {
    SCOTCH_errorPrint ("usage: %s graph_file strategy|- status|save|free", argv[0]);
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
  SCOTCH_dgraphData (&grafdat, &baseval, &vertglbnbr, &vertlocnbr, NULL, NULL, NULL, NULL, NULL,
                     NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);

  if ((SCOTCH_stratInit (&stradat) != 0) ||
      ((strcmp (argv[2], "-") != 0) &&            /* Default strategy is built by the computation itself */
       (SCOTCH_stratDgraphOrder (&stradat, argv[2]) != 0))) {
    SCOTCH_errorPrint ("main: cannot build ordering strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphOrderInit (&grafdat, &ordedat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize ordering");
    exit (EXIT_FAILURE);
  }

  fiArm (-1);                                     /* Allocation of FI_NTH fails on process of FI_RANK */
  o = SCOTCH_dgraphOrderCompute (&grafdat, &ordedat, &stradat);
  reduloctab[0] = fiDisarm ();
  reduloctab[1] = (o != 0) ? 1 : 0;

  if (MPI_Allreduce (reduloctab, reduglbtab, 2, MPI_INT, MPI_SUM, MPI_COMM_WORLD) != MPI_SUCCESS) { /* Processes meet again, if all of them returned */
    SCOTCH_errorPrint ("main: communication error (1)");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[0] == 0) {                       /* Allocation to fail does not exist: nothing was tested */
    SCOTCH_errorPrint ("main: no allocation failed");
    MPI_Finalize ();
    exit (77);
  }

  if (chekval != CHECKFREE) {
    if ((reduglbtab[1] != 0) && (reduglbtab[1] != procglbnbr)) {
      SCOTCH_errorPrint ("main: ordering failed on %d of %d processes only", reduglbtab[1], procglbnbr);
      exit (EXIT_FAILURE);
    }

    if (reduglbtab[1] == 0) {                     /* If ordering was computed in spite of the failure, check it */
      if (((permloctab = malloc ((vertlocnbr + 1) * sizeof (SCOTCH_Num))) == NULL) ||
          ((flagloctab = malloc ((vertglbnbr + 1) * sizeof (int)))        == NULL) ||
          ((flagglbtab = malloc ((vertglbnbr + 1) * sizeof (int)))        == NULL)) {
        SCOTCH_errorPrint ("main: out of memory");
        exit (EXIT_FAILURE);
      }
      memset (permloctab, ~0, vertlocnbr * sizeof (SCOTCH_Num)); /* No index yet */
      memset (flagloctab, 0,  vertglbnbr * sizeof (int));

      if (SCOTCH_dgraphOrderPerm (&grafdat, &ordedat, permloctab) != 0) {
        SCOTCH_errorPrint ("main: ordering succeeded on every process but its permutation cannot be computed");
        exit (EXIT_FAILURE);
      }
      for (vertlocnum = 0; vertlocnum < vertlocnbr; vertlocnum ++) {
        SCOTCH_Num          permval;

        permval = permloctab[vertlocnum] - baseval;
        if ((permval >= 0) && (permval < vertglbnbr))
          flagloctab[permval] ++;
      }
      if (MPI_Allreduce (flagloctab, flagglbtab, (int) vertglbnbr, MPI_INT, MPI_SUM, MPI_COMM_WORLD) != MPI_SUCCESS) {
        SCOTCH_errorPrint ("main: communication error (2)");
        exit (EXIT_FAILURE);
      }
      for (vertglbnum = 0; vertglbnum < vertglbnbr; vertglbnum ++) {
        if (flagglbtab[vertglbnum] != 1) {
          SCOTCH_errorPrint ("main: ordering succeeded on every process but is not a permutation (index %ld is the one of %d vertices)",
                             (long) (vertglbnum + baseval), flagglbtab[vertglbnum]);
          exit (EXIT_FAILURE);
        }
      }

      free (flagglbtab);
      free (flagloctab);
      free (permloctab);
    }
  }

  if (chekval == CHECKSAVE) {
    int                 failglbnbr;               /* Number of processes on which ordering failed */

    failglbnbr = reduglbtab[1];
    fileptr    = NULL;
    if ((proclocnum == 0) &&
        ((fileptr = fopen ("test_scotch_dgraph_order_strat_fail.ord", "w")) == NULL)) { /* In working directory */
      SCOTCH_errorPrint ("main: cannot open ordering file");
      exit (EXIT_FAILURE);
    }
    o = SCOTCH_dgraphOrderSave (&grafdat, &ordedat, fileptr);
    if (fileptr != NULL)
      fclose (fileptr);

    reduloctab[0] = (o != 0) ? 1 : 0;
    if (MPI_Allreduce (reduloctab, reduglbtab, 1, MPI_INT, MPI_SUM, MPI_COMM_WORLD) != MPI_SUCCESS) { /* Processes meet again, if all of them returned */
      SCOTCH_errorPrint ("main: communication error (3)");
      exit (EXIT_FAILURE);
    }
    if ((failglbnbr != 0) && (reduglbtab[0] != procglbnbr)) {
      SCOTCH_errorPrint ("main: ordering that could not be computed was saved without error on %d of %d processes",
                         procglbnbr - reduglbtab[0], procglbnbr);
      exit (EXIT_FAILURE);
    }
    if ((failglbnbr == 0) && (reduglbtab[0] != 0)) {
      SCOTCH_errorPrint ("main: cannot save ordering");
      exit (EXIT_FAILURE);
    }
  }

  SCOTCH_dgraphOrderExit (&grafdat, &ordedat);
  SCOTCH_stratExit       (&stradat);
  SCOTCH_dgraphExit      (&grafdat);
  MPI_Comm_free          (&proccomm);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
