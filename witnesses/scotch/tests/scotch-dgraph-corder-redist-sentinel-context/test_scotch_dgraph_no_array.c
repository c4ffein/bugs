/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls routines of the distributed graph API with the graph
**  itself given in place of the arrays that the caller does not provide
**  or does not want, which is how the Fortran interface, and a C caller
**  that mimics it, say "no array". The graph is used as it is, or bound
**  to a context: the routines must behave the same in both cases.
**
**  Usage: test_scotch_dgraph_no_array redist|corder plain|bound graph_file
**    redist : SCOTCH_dgraphRedist() without a permutation array: the
**             graph must be redistributed, every vertex going to the
**             next process
**    corder : SCOTCH_dgraphCorderInit() without any of its five output
**             arrays, then SCOTCH_dgraphOrderGather(): the ordering must
**             be gathered, and the graph left as it was
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mpi.h>

#include "ptscotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Context      contdat;
  SCOTCH_Dgraph       orggrafdat;                 /* Graph as loaded            */
  SCOTCH_Dgraph       bndgrafdat;                 /* Graph bound to the context */
  SCOTCH_Dgraph       savgrafdat;                 /* Copy of the graph given    */
  SCOTCH_Dgraph *     grafptr;                    /* Graph given to the routine */
  SCOTCH_Num          vertglbnbr;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertlocnum;
  FILE *              fileptr;
  int                 procglbnbr;
  int                 proclocnum;
  int                 thrdprolvl;
  int                 redival;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize MPI");
    exit (EXIT_FAILURE);
  }
  if ((argc != 4) ||
      ((strcmp (argv[1], "redist") != 0) && (strcmp (argv[1], "corder") != 0)) ||
      ((strcmp (argv[2], "plain")  != 0) && (strcmp (argv[2], "bound")  != 0))) {
    SCOTCH_errorPrint ("usage: %s redist|corder plain|bound graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }
  redival = (strcmp (argv[1], "redist") == 0);

  MPI_Comm_size (MPI_COMM_WORLD, &procglbnbr);
  MPI_Comm_rank (MPI_COMM_WORLD, &proclocnum);

  if (SCOTCH_dgraphInit (&orggrafdat, MPI_COMM_WORLD) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  fileptr = NULL;
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[3], "r")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphLoad (&orggrafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  if (fileptr != NULL)
    fclose (fileptr);
  SCOTCH_dgraphSize (&orggrafdat, &vertglbnbr, &vertlocnbr, NULL, NULL);

  grafptr = &orggrafdat;
  if (strcmp (argv[2], "bound") == 0) {
    if ((SCOTCH_contextInit       (&contdat)                           != 0) ||
        (SCOTCH_contextBindDgraph (&contdat, &orggrafdat, &bndgrafdat) != 0)) {
      SCOTCH_errorPrint ("main: cannot bind graph to context");
      exit (EXIT_FAILURE);
    }
    grafptr = &bndgrafdat;
  }

  if (redival != 0) {                             /* Redistribution without a permutation array */
    SCOTCH_Dgraph       redgrafdat;
    SCOTCH_Num *        partloctab;
    SCOTCH_Num          redvertglbnbr;

    if ((partloctab = malloc ((vertlocnbr + 1) * sizeof (SCOTCH_Num))) == NULL) {
      SCOTCH_errorPrint ("main: out of memory");
      exit (EXIT_FAILURE);
    }
    for (vertlocnum = 0; vertlocnum < vertlocnbr; vertlocnum ++)
      partloctab[vertlocnum] = (proclocnum + 1) % procglbnbr;

    if (SCOTCH_dgraphInit (&redgrafdat, MPI_COMM_WORLD) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize redistributed graph");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_dgraphRedist (grafptr, partloctab, (SCOTCH_Num *) grafptr, 0, 0, &redgrafdat) != 0) {
      SCOTCH_errorPrint ("main: cannot redistribute graph");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_dgraphCheck (&redgrafdat) != 0) {
      SCOTCH_errorPrint ("main: invalid redistributed graph");
      exit (EXIT_FAILURE);
    }
    SCOTCH_dgraphSize (&redgrafdat, &redvertglbnbr, NULL, NULL, NULL);
    if (redvertglbnbr != vertglbnbr) {
      SCOTCH_errorPrint ("main: redistributed graph has %ld vertices, not %ld", (long) redvertglbnbr, (long) vertglbnbr);
      exit (EXIT_FAILURE);
    }

    SCOTCH_dgraphExit (&redgrafdat);
    free (partloctab);
  }
  else {                                          /* Centralized ordering without any output array */
    SCOTCH_Dordering    dorddat;
    SCOTCH_Ordering     corddat;
    SCOTCH_Strat        stradat;

    if ((SCOTCH_stratInit       (&stradat)                    != 0) ||
        (SCOTCH_dgraphOrderInit (grafptr, &dorddat)           != 0) ||
        (SCOTCH_dgraphOrderCompute (grafptr, &dorddat, &stradat) != 0)) {
      SCOTCH_errorPrint ("main: cannot order graph");
      exit (EXIT_FAILURE);
    }

    memcpy (&savgrafdat, grafptr, sizeof (SCOTCH_Dgraph)); /* Both routines take the graph as a constant */
    if (proclocnum == 0) {
      if (SCOTCH_dgraphCorderInit (grafptr, &corddat,
                                   (SCOTCH_Num *) grafptr, (SCOTCH_Num *) grafptr, (SCOTCH_Num *) grafptr,
                                   (SCOTCH_Num *) grafptr, (SCOTCH_Num *) grafptr) != 0) {
        SCOTCH_errorPrint ("main: cannot initialize centralized ordering");
        exit (EXIT_FAILURE);
      }
    }
    if (SCOTCH_dgraphOrderGather (grafptr, &dorddat, (proclocnum == 0) ? &corddat : NULL) != 0) {
      SCOTCH_errorPrint ("main: cannot gather ordering");
      exit (EXIT_FAILURE);
    }
    if (memcmp (&savgrafdat, grafptr, sizeof (SCOTCH_Dgraph)) != 0) {
      SCOTCH_errorPrint ("main: the graph given in place of the arrays of the centralized ordering was written into");
      exit (EXIT_FAILURE);
    }

    if (proclocnum == 0)
      SCOTCH_dgraphCorderExit (grafptr, &corddat);
    SCOTCH_dgraphOrderExit (grafptr, &dorddat);
    SCOTCH_stratExit (&stradat);
  }

  if (grafptr == &bndgrafdat) {
    SCOTCH_dgraphExit  (&bndgrafdat);
    SCOTCH_contextExit (&contdat);
  }
  SCOTCH_dgraphExit (&orggrafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
