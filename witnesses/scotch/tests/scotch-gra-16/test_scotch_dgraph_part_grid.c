/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test partitions a distributed two-dimensional grid with
**  SCOTCH_dgraphPart() and the default strategy, and checks that every
**  vertex gets a part.
**
**  The grid is distributed by rows: each process holds the same number
**  of consecutive rows, give or take one. It has to be large enough for
**  the parallel bipartitioning methods to work on a band graph that is
**  still distributed: a 300x300 grid on 4 processes is.
**
**  Usage: test_scotch_dgraph_part_grid width partnbr
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

#include "ptscotch.h"

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 procglbnbr;
  int                 proclocnum;
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          widtnbr;
  SCOTCH_Num          partnbr;
  SCOTCH_Num          rowlocbas;                  /* First row held by this process */
  SCOTCH_Num          rowlocnnd;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num *        vertloctab;
  SCOTCH_Num *        edgeloctab;
  SCOTCH_Num *        partloctab;
  SCOTCH_Num          edgelocnbr;
  int                 reduloctab[2];
  int                 reduglbtab[2];
#ifdef SCOTCH_PTHREAD
  int                 thrdprolvl;
#endif /* SCOTCH_PTHREAD */

  SCOTCH_errorProg (argv[0]);

#ifdef SCOTCH_PTHREAD
  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize (1)");
    exit (EXIT_FAILURE);
  }
#else /* SCOTCH_PTHREAD */
  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize (2)");
    exit (EXIT_FAILURE);
  }
#endif /* SCOTCH_PTHREAD */

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s width partnbr", argv[0]);
    exit (EXIT_FAILURE);
  }
  widtnbr = (SCOTCH_Num) atol (argv[1]);
  partnbr = (SCOTCH_Num) atol (argv[2]);

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  if ((widtnbr < (SCOTCH_Num) procglbnbr) || (partnbr < 1)) {
    SCOTCH_errorPrint ("main: invalid parameters");
    exit (EXIT_FAILURE);
  }

  SCOTCH_randomProc (proclocnum);

  rowlocbas  = (widtnbr * (SCOTCH_Num) proclocnum)       / (SCOTCH_Num) procglbnbr;
  rowlocnnd  = (widtnbr * (SCOTCH_Num) (proclocnum + 1)) / (SCOTCH_Num) procglbnbr;
  vertlocnbr = (rowlocnnd - rowlocbas) * widtnbr;

  if (((vertloctab = malloc ((vertlocnbr + 1) * sizeof (SCOTCH_Num))) == NULL) ||
      ((edgeloctab = malloc (vertlocnbr * 4   * sizeof (SCOTCH_Num))) == NULL) ||
      ((partloctab = malloc (vertlocnbr       * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertlocnum = 0, edgelocnbr = 0; vertlocnum < vertlocnbr; vertlocnum ++) {
    SCOTCH_Num          vertglbnum;
    SCOTCH_Num          posxval;
    SCOTCH_Num          posyval;

    vertglbnum = rowlocbas * widtnbr + vertlocnum;
    posxval    = vertglbnum % widtnbr;
    posyval    = vertglbnum / widtnbr;
    vertloctab[vertlocnum] = edgelocnbr;
    if (posxval > 0)
      edgeloctab[edgelocnbr ++] = vertglbnum - 1;
    if (posxval < (widtnbr - 1))
      edgeloctab[edgelocnbr ++] = vertglbnum + 1;
    if (posyval > 0)
      edgeloctab[edgelocnbr ++] = vertglbnum - widtnbr;
    if (posyval < (widtnbr - 1))
      edgeloctab[edgelocnbr ++] = vertglbnum + widtnbr;
    partloctab[vertlocnum] = -1;
  }
  vertloctab[vertlocnbr] = edgelocnbr;

  if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphBuild (&grafdat, 0, vertlocnbr, vertlocnbr, vertloctab, NULL, NULL, NULL,
                          edgelocnbr, edgelocnbr, edgeloctab, NULL, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphCheck (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid graph");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }

  reduloctab[0] = SCOTCH_dgraphPart (&grafdat, partnbr, &stradat, partloctab);
  reduloctab[1] = 0;
  if (reduloctab[0] == 0) {
    for (vertlocnum = 0; vertlocnum < vertlocnbr; vertlocnum ++) {
      if ((partloctab[vertlocnum] < 0) || (partloctab[vertlocnum] >= partnbr)) {
        reduloctab[1] = 1;
        break;
      }
    }
  }
  if (MPI_Allreduce (reduloctab, reduglbtab, 2, MPI_INT, MPI_MAX, proccomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[0] != 0) {
    SCOTCH_errorPrint ("main: cannot partition graph");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[1] != 0) {
    SCOTCH_errorPrint ("main: invalid part");
    exit (EXIT_FAILURE);
  }

  SCOTCH_stratExit  (&stradat);
  SCOTCH_dgraphExit (&grafdat);
  free (partloctab);
  free (edgeloctab);
  free (vertloctab);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
