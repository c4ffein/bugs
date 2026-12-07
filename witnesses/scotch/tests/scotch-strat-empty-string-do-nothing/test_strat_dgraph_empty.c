/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test gives an empty strategy string to SCOTCH_stratDgraphMap()
**  or to SCOTCH_stratDgraphOrder(). A strategy is made of one method
**  at least: either the empty string is refused, or it stands for no
**  choice of the user, that is, for the default strategy.
**
**  When the string is accepted, the test partitions or orders the
**  distributed graph with the strategy. Either the computation fails,
**  which is another way of refusing the strategy, or its result is the
**  one of a strategy that was only initialized. Both computations are
**  made on one thread per process, from the same state of the
**  pseudo-random generator.
**
**  Usage: test_strat_dgraph_empty map|order graph_file
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mpi.h>

#include "ptscotch.h"

#define PARTNBR                     4

/* This routine partitions or orders the graph
** with the strategy of the given string, or
** with the default strategy if there is none.
** It returns:
** - 0   : if the result has been computed.
** - 1   : if the strategy string is refused, or
**         if the computation fails with it.
** It exits on error.
*/

static
int
dgraphCompute (
SCOTCH_Context * const      contptr,
SCOTCH_Dgraph * const       grafptr,
const int                   ordeval,              /* Order if set, else partition      */
const char * const          stratptr,             /* Strategy string, NULL for default */
const SCOTCH_Num            vertlocnbr,
SCOTCH_Num * const          resuloctab)           /* Local part array, or permutation  */
{
  SCOTCH_Dordering    ordedat;
  SCOTCH_Strat        stradat;
  int                 o;

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (stratptr != NULL) {                         /* An error message is expected if the string is refused */
    o = (ordeval != 0)
        ? SCOTCH_stratDgraphOrder (&stradat, stratptr)
        : SCOTCH_stratDgraphMap   (&stradat, stratptr);
    if (o != 0) {
      SCOTCH_stratExit (&stradat);
      return (1);
    }
  }

  memset (resuloctab, ~0, vertlocnbr * sizeof (SCOTCH_Num));
  SCOTCH_contextRandomReset (contptr);
  if (ordeval != 0) {
    if (SCOTCH_dgraphOrderInit (grafptr, &ordedat) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize ordering");
      exit (EXIT_FAILURE);
    }
    o = SCOTCH_dgraphOrderCompute (grafptr, &ordedat, &stradat);
    if (o == 0)
      o = SCOTCH_dgraphOrderPerm (grafptr, &ordedat, resuloctab);
    SCOTCH_dgraphOrderExit (grafptr, &ordedat);
  }
  else
    o = SCOTCH_dgraphPart (grafptr, PARTNBR, &stradat, resuloctab);
  SCOTCH_stratExit (&stradat);
  if ((o != 0) && (stratptr == NULL)) {
    SCOTCH_errorPrint ("main: cannot compute %s with default strategy", (ordeval != 0) ? "ordering" : "partition");
    exit (EXIT_FAILURE);
  }

  return ((o != 0) ? 1 : 0);
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Context      contdat;
  SCOTCH_Dgraph       orggrafdat;                 /* Graph as loaded          */
  SCOTCH_Dgraph       grafdat;                    /* Graph bound to a context */
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num *        dfltloctab;                 /* Result of the default strategy */
  SCOTCH_Num *        resuloctab;                 /* Result of the empty strategy   */
  FILE *              fileptr;
  int                 proclocnum;
  int                 thrdprolvl;
  int                 difflocnbr;
  int                 diffglbnbr;
  int                 ordeval;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize MPI");
    exit (EXIT_FAILURE);
  }

  if ((argc != 3) ||
      ((strcmp (argv[1], "map") != 0) && (strcmp (argv[1], "order") != 0))) {
    SCOTCH_errorPrint ("usage: %s map|order graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }
  ordeval = (strcmp (argv[1], "order") == 0);

  MPI_Comm_rank (MPI_COMM_WORLD, &proclocnum);

  if (SCOTCH_dgraphInit (&orggrafdat, MPI_COMM_WORLD) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  fileptr = NULL;
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[2], "r")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphLoad (&orggrafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  if (fileptr != NULL)
    fclose (fileptr);
  SCOTCH_dgraphData (&orggrafdat, NULL, NULL, &vertlocnbr, NULL, NULL, NULL, NULL, NULL, NULL,
                     NULL, NULL, NULL, NULL, NULL, NULL, NULL);

  if ((SCOTCH_contextInit        (&contdat)          != 0) || /* One thread: the same computation twice gives the same result */
      (SCOTCH_contextThreadSpawn (&contdat, 1, NULL) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }
  if ((SCOTCH_dgraphInit        (&grafdat, MPI_COMM_WORLD)        != 0) ||
      (SCOTCH_contextBindDgraph (&contdat, &orggrafdat, &grafdat) != 0)) {
    SCOTCH_errorPrint ("main: cannot bind graph to context");
    exit (EXIT_FAILURE);
  }

  if (((dfltloctab = malloc ((vertlocnbr + 1) * sizeof (SCOTCH_Num))) == NULL) || /* A process may hold no vertex */
      ((resuloctab = malloc ((vertlocnbr + 1) * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  difflocnbr = 0;
  dgraphCompute (&contdat, &grafdat, ordeval, NULL, vertlocnbr, dfltloctab);
  if (dgraphCompute (&contdat, &grafdat, ordeval, "", vertlocnbr, resuloctab) == 0) { /* If empty string accepted, on every process */
    for (vertlocnum = 0; vertlocnum < vertlocnbr; vertlocnum ++) {
      if (resuloctab[vertlocnum] != dfltloctab[vertlocnum]) {
        if (difflocnbr ++ == 0)
          SCOTCH_errorPrint ((ordeval != 0)
                             ? "main: empty ordering strategy accepted, but it gives local vertex %ld index %ld, not index %ld of the default strategy"
                             : "main: empty mapping strategy accepted, but it puts local vertex %ld in part %ld, not in part %ld of the default strategy",
                             (long) vertlocnum, (long) resuloctab[vertlocnum], (long) dfltloctab[vertlocnum]);
      }
    }
  }
  if (MPI_Allreduce (&difflocnbr, &diffglbnbr, 1, MPI_INT, MPI_SUM, MPI_COMM_WORLD) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }

  free (resuloctab);
  free (dfltloctab);
  SCOTCH_dgraphExit  (&grafdat);
  SCOTCH_dgraphExit  (&orggrafdat);
  SCOTCH_contextExit (&contdat);

  MPI_Finalize ();
  exit ((diffglbnbr == 0) ? EXIT_SUCCESS : EXIT_FAILURE);
}
