/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks that SCOTCH_dgraphPart() withstands the failure
**  of the reallocation by which kdgraphMapRbPartSequ() shrinks the
**  domain array of a mapping fragment to its used size.  The array
**  to shrink is still valid: the routine may keep it, or report an
**  error, but must not lose it.  The test partitions a distributed
**  graph and checks that the routine either returns an error or
**  yields a valid partition.
**
**  The reallocation is made to fail by the preloaded failalloc
**  library.  The test is skipped when no allocation was made to fail.
*/

#define _GNU_SOURCE
#include <dlfcn.h>
#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

#include "ptscotch.h"

#define EXIT_SKIP                   77
#define PARTNBR                     4

/*********************/
/*                   */
/* The main routine. */
/*                   */
/*********************/

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 proclocnum;
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num *        partloctab;
  volatile long *     failptr;                    /* Number of allocations made to fail */
  long                failglbnbr;
  long                faillocnbr;
  FILE *              fileptr;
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

  proccomm = MPI_COMM_WORLD;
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
  if ((partloctab = malloc ((vertlocnbr + 1) * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertlocnum = 0; vertlocnum < vertlocnbr; vertlocnum ++)
    partloctab[vertlocnum] = -1;

  SCOTCH_stratInit (&stradat);                    /* Default strategy */

  o = SCOTCH_dgraphPart (&grafdat, PARTNBR, &stradat, partloctab);

  failptr    = (volatile long *) dlsym (RTLD_DEFAULT, "failalloc_nbr");
  faillocnbr = (failptr != NULL) ? *failptr : 0;
  if (MPI_Allreduce (&faillocnbr, &failglbnbr, 1, MPI_LONG, MPI_SUM, proccomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }
  if (failglbnbr == 0) {
    SCOTCH_errorPrint ("main: no allocation was made to fail");
    exit (EXIT_SKIP);
  }

  if (o == 0) {                                   /* An error is a valid outcome; a wrong partition is not */
    for (vertlocnum = 0; vertlocnum < vertlocnbr; vertlocnum ++) {
      if ((partloctab[vertlocnum] < 0) || (partloctab[vertlocnum] >= PARTNBR)) {
        SCOTCH_errorPrint ("main: invalid partition");
        exit (EXIT_FAILURE);
      }
    }
  }

  free (partloctab);
  SCOTCH_stratExit  (&stradat);
  SCOTCH_dgraphExit (&grafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
