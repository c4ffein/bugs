/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test orders a distributed graph by nested dissection with
**  SCOTCH_dgraphOrderCompute() and the default strategy, while the
**  preloaded allocation shim (fishim.c) makes one memory allocation of
**  the computation fail on one process. MPI is initialized without
**  thread support, so that the two separated parts are folded and
**  ordered in sequence.
**
**  Whatever the allocation that fails, every process must return, and
**  all of them must return the same value: either the computation
**  fails on all of them, or the failure could be coped with and the
**  ordering which is returned is a permutation of the vertices.
**
**  Usage: test_scotch_dgraph_order_fail graph_file
**    with, in the environment, FI_NTH (the allocation that fails),
**    FI_RANK (the process on which it fails) and possibly FI_FROM
**    (the routine whose allocations are counted).
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
  int                 procnum;
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Dordering    ordedat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertglbnbr;
  SCOTCH_Num          vertglbnum;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num *        permloctab;
  SCOTCH_Num *        permglbtab;
  char *              flagglbtab;
  int                 vertloctmp;
  int *               vertcnttab;
  int *               vertdsptab;
  FILE *              fileptr;
  int                 reduloctab[2];
  int                 reduglbtab[2];
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {   /* No thread support: the two parts are processed in sequence */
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

  SCOTCH_stratInit (&stradat);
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
  if ((reduglbtab[1] != 0) && (reduglbtab[1] != procglbnbr)) {
    SCOTCH_errorPrint ("main: ordering failed on %d of %d processes only", reduglbtab[1], procglbnbr);
    exit (EXIT_FAILURE);
  }

  if (reduglbtab[1] == 0) {                       /* If ordering was computed in spite of the failure, check it */
    if (((permloctab = malloc ((vertlocnbr + 1) * sizeof (SCOTCH_Num))) == NULL) ||
        ((permglbtab = malloc ((vertglbnbr + 1) * sizeof (SCOTCH_Num))) == NULL) ||
        ((flagglbtab = malloc ((vertglbnbr + 1) * sizeof (char)))       == NULL) ||
        ((vertcnttab = malloc (procglbnbr * 2   * sizeof (int)))        == NULL)) {
      SCOTCH_errorPrint ("main: out of memory");
      exit (EXIT_FAILURE);
    }
    vertdsptab = vertcnttab + procglbnbr;

    if (SCOTCH_dgraphOrderPerm (&grafdat, &ordedat, permloctab) != 0) {
      SCOTCH_errorPrint ("main: cannot compute permutation");
      exit (EXIT_FAILURE);
    }
    vertloctmp = (int) vertlocnbr;
    if (MPI_Gather (&vertloctmp, 1, MPI_INT, vertcnttab, 1, MPI_INT, 0, MPI_COMM_WORLD) != MPI_SUCCESS) {
      SCOTCH_errorPrint ("main: communication error (2)");
      exit (EXIT_FAILURE);
    }
    if (proclocnum == 0) {
      for (procnum = 0, vertdsptab[0] = 0; procnum < (procglbnbr - 1); procnum ++)
        vertdsptab[procnum + 1] = vertdsptab[procnum] + vertcnttab[procnum];
    }
    if (MPI_Gatherv (permloctab, vertloctmp, SCOTCH_NUM_MPI,
                     permglbtab, vertcnttab, vertdsptab, SCOTCH_NUM_MPI, 0, MPI_COMM_WORLD) != MPI_SUCCESS) {
      SCOTCH_errorPrint ("main: communication error (3)");
      exit (EXIT_FAILURE);
    }
    if (proclocnum == 0) {
      memset (flagglbtab, 0, vertglbnbr * sizeof (char));
      for (vertglbnum = 0; vertglbnum < vertglbnbr; vertglbnum ++) {
        SCOTCH_Num          permglbval;

        permglbval = permglbtab[vertglbnum] - baseval;
        if ((permglbval < 0) || (permglbval >= vertglbnbr) || (flagglbtab[permglbval] != 0)) {
          SCOTCH_errorPrint ("main: invalid ordering");
          exit (EXIT_FAILURE);
        }
        flagglbtab[permglbval] = 1;
      }
    }

    free (vertcnttab);
    free (flagglbtab);
    free (permglbtab);
    free (permloctab);
  }

  MPI_Finalize ();                                /* Objects of a failed computation are left as they are */
  exit (EXIT_SUCCESS);
}
