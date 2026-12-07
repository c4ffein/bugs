/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test orders a distributed graph with the parallel ordering
**  strategy given on the command line and checks that the result is
**  an ordering: the permutation that the processes get maps the
**  vertices onto all of the indices, each of them once, and so does
**  the ordering once saved. When a reference strategy is given, it
**  also checks that the ordering is the one that the reference
**  strategy yields, which is how a conditional strategy is seen to
**  take the branch it must take.
**
**  Usage: test_dgraph_order_strat graph_file ordering_file strategy [reference_strategy]
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mpi.h>

#include "ptscotch.h"

/* This routine orders the graph with the given
** strategy, and checks the permutation that the
** processes get and the one that they save. It
** returns only if both are permutations.
*/

static
void
dgraphOrder (
SCOTCH_Dgraph * const       grafptr,
const char * const          stratptr,
const char * const          nameptr,              /* Name of the file to save the ordering to */
const SCOTCH_Num            baseval,
const SCOTCH_Num            vertglbnbr,
const SCOTCH_Num            vertlocnbr,
SCOTCH_Num * const          permloctab,
int * const                 flagloctab,           /* Number of times each index is used, on this process */
int * const                 flagglbtab)           /* Number of times each index is used, on all of them  */
{
  SCOTCH_Dordering    ordedat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num          vertglbnum;
  FILE *              fileptr;
  long                vertnbr;
  long                vlblval;
  long                permval;
  int                 proclocnum;

  MPI_Comm_rank (MPI_COMM_WORLD, &proclocnum);

  if ((SCOTCH_stratInit (&stradat) != 0) ||
      (SCOTCH_stratDgraphOrder (&stradat, stratptr) != 0)) {
    SCOTCH_errorPrint ("main: cannot build ordering strategy \"%s\"", stratptr);
    exit (EXIT_FAILURE);
  }

  SCOTCH_randomReset ();
  if (SCOTCH_dgraphOrderInit (grafptr, &ordedat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize ordering");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphOrderCompute (grafptr, &ordedat, &stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot order graph with strategy \"%s\"", stratptr);
    exit (EXIT_FAILURE);
  }
  memset (permloctab, 0, vertlocnbr * sizeof (SCOTCH_Num));
  if (SCOTCH_dgraphOrderPerm (grafptr, &ordedat, permloctab) != 0) {
    SCOTCH_errorPrint ("main: cannot get permutation of strategy \"%s\"", stratptr);
    exit (EXIT_FAILURE);
  }
  fileptr = NULL;
  if ((proclocnum == 0) &&
      ((fileptr = fopen (nameptr, "w")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open ordering file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphOrderSave (grafptr, &ordedat, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot save ordering of strategy \"%s\"", stratptr);
    exit (EXIT_FAILURE);
  }
  if (fileptr != NULL)
    fclose (fileptr);
  SCOTCH_dgraphOrderExit (grafptr, &ordedat);
  SCOTCH_stratExit (&stradat);

  memset (flagloctab, 0, vertglbnbr * sizeof (int));
  for (vertlocnum = 0; vertlocnum < vertlocnbr; vertlocnum ++) {
    SCOTCH_Num          permval;

    permval = permloctab[vertlocnum];
    if ((permval < baseval) || (permval >= (baseval + vertglbnbr))) {
      SCOTCH_errorPrint ("main: strategy \"%s\" does not yield a permutation (index %ld)", stratptr, (long) permval);
      exit (EXIT_FAILURE);
    }
    flagloctab[permval - baseval] ++;
  }
  if (MPI_Allreduce (flagloctab, flagglbtab, (int) vertglbnbr, MPI_INT, MPI_SUM, MPI_COMM_WORLD) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }
  for (vertglbnum = 0; vertglbnum < vertglbnbr; vertglbnum ++) {
    if (flagglbtab[vertglbnum] != 1) {
      if (proclocnum == 0)
        SCOTCH_errorPrint ("main: strategy \"%s\" does not yield a permutation (index %ld is the one of %d vertices)",
                           stratptr, (long) (vertglbnum + baseval), flagglbtab[vertglbnum]);
      exit (EXIT_FAILURE);
    }
  }

  if (proclocnum == 0) {                          /* The saved ordering: a number of vertices, then a label and an index for each */
    if ((fileptr = fopen (nameptr, "r")) == NULL) {
      SCOTCH_errorPrint ("main: cannot read ordering file");
      exit (EXIT_FAILURE);
    }
    if ((fscanf (fileptr, "%ld", &vertnbr) != 1) ||
        (vertnbr != (long) vertglbnbr)) {
      SCOTCH_errorPrint ("main: invalid number of vertices in ordering file");
      exit (EXIT_FAILURE);
    }
    memset (flagglbtab, 0, vertglbnbr * sizeof (int));
    for (vertglbnum = 0; vertglbnum < vertglbnbr; vertglbnum ++) {
      if ((fscanf (fileptr, "%ld%ld", &vlblval, &permval) != 2) ||
          (permval < (long) baseval) || (permval >= (long) (baseval + vertglbnbr)) ||
          (flagglbtab[permval - baseval] ++ != 0)) {
        SCOTCH_errorPrint ("main: strategy \"%s\" does not save a permutation (line %ld)", stratptr, (long) (vertglbnum + 2));
        exit (EXIT_FAILURE);
      }
    }
    fclose (fileptr);
  }
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertglbnbr;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num *        permloctab;
  SCOTCH_Num *        prefloctab;
  int *               flagloctab;
  int *               flagglbtab;
  FILE *              fileptr;
  int                 proclocnum;
  int                 thrdprolvl;
  int                 difflocnbr;
  int                 diffglbnbr;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize MPI");
    exit (EXIT_FAILURE);
  }

  if ((argc != 4) && (argc != 5)) {
    SCOTCH_errorPrint ("usage: %s graph_file ordering_file strategy [reference_strategy]", argv[0]);
    exit (EXIT_FAILURE);
  }

  MPI_Comm_rank (MPI_COMM_WORLD, &proclocnum);

  if (SCOTCH_dgraphInit (&grafdat, MPI_COMM_WORLD) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  fileptr = NULL;
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[1], "r")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphLoad (&grafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  if (fileptr != NULL)
    fclose (fileptr);
  SCOTCH_dgraphData (&grafdat, &baseval, &vertglbnbr, &vertlocnbr, NULL, NULL, NULL, NULL, NULL, NULL,
                     NULL, NULL, NULL, NULL, NULL, NULL, NULL);

  permloctab = malloc ((vertlocnbr + 1) * sizeof (SCOTCH_Num)); /* A process may hold no vertex */
  prefloctab = malloc ((vertlocnbr + 1) * sizeof (SCOTCH_Num));
  flagloctab = malloc (vertglbnbr * sizeof (int));
  flagglbtab = malloc (vertglbnbr * sizeof (int));
  if ((permloctab == NULL) || (prefloctab == NULL) || (flagloctab == NULL) || (flagglbtab == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  if (argc == 5)                                  /* Ordering of reference */
    dgraphOrder (&grafdat, argv[4], argv[2], baseval, vertglbnbr, vertlocnbr, prefloctab, flagloctab, flagglbtab);
  dgraphOrder (&grafdat, argv[3], argv[2], baseval, vertglbnbr, vertlocnbr, permloctab, flagloctab, flagglbtab);

  if (argc == 5) {
    for (vertlocnum = 0, difflocnbr = 0; vertlocnum < vertlocnbr; vertlocnum ++) {
      if (permloctab[vertlocnum] != prefloctab[vertlocnum])
        difflocnbr ++;
    }
    if (MPI_Allreduce (&difflocnbr, &diffglbnbr, 1, MPI_INT, MPI_SUM, MPI_COMM_WORLD) != MPI_SUCCESS) {
      SCOTCH_errorPrint ("main: communication error");
      exit (EXIT_FAILURE);
    }
    if (diffglbnbr != 0) {
      if (proclocnum == 0)
        SCOTCH_errorPrint ("main: strategy \"%s\" does not yield the ordering of strategy \"%s\" (%d vertices of %ld have another index)",
                           argv[3], argv[4], diffglbnbr, (long) vertglbnbr);
      exit (EXIT_FAILURE);
    }
  }

  free (flagglbtab);
  free (flagloctab);
  free (prefloctab);
  free (permloctab);
  SCOTCH_dgraphExit (&grafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
