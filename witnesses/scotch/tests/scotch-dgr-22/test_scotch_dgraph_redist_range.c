/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test redistributes, with SCOTCH_dgraphRedist(), a distributed
**  graph the local parts of which have more arcs than an int can hold,
**  which is what MPI takes as the size of a message.  The routine must
**  refuse it, on every process.  It needs 64-bit SCOTCH_Num's.
**
**  The graph is a fake: each process declares a few vertices of degree
**  2^30, and an edge array that is address space only, which no routine
**  has to read before the amounts of data to exchange are known.  The
**  integer overflow of a count is for the sanitizer to catch.
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>

#include "ptscotch.h"

#define VERTLOCNBR                  3             /* Number of local vertices */
#define DEGRVAL                     0x40000000LL  /* Their degree: 2^30       */

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 proclocnum;
  SCOTCH_Dgraph       orggrafdat;
  SCOTCH_Dgraph       redgrafdat;
  SCOTCH_Num          vertloctab[VERTLOCNBR + 1];
  SCOTCH_Num          partloctab[VERTLOCNBR];
  SCOTCH_Num          permgsttab[VERTLOCNBR];
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num          edgelocnbr;
  SCOTCH_Num *        edgeloctab;
  int                 o;
#ifdef SCOTCH_PTHREAD
  int                 thrdprolvl;
#endif /* SCOTCH_PTHREAD */

  SCOTCH_errorProg (argv[0]);

#ifdef SCOTCH_PTHREAD
  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
#else /* SCOTCH_PTHREAD */
  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {
#endif /* SCOTCH_PTHREAD */
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if (sizeof (SCOTCH_Num) < 8) {                  /* Sizes always fit in an int with 32-bit integers */
    MPI_Finalize ();
    exit (77);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_rank (proccomm, &proclocnum);

  for (vertlocnum = 0; vertlocnum <= VERTLOCNBR; vertlocnum ++)
    vertloctab[vertlocnum] = (SCOTCH_Num) (vertlocnum * DEGRVAL);
  edgelocnbr = vertloctab[VERTLOCNBR];            /* 3 * 2^30 arcs */
  for (vertlocnum = 0; vertlocnum < VERTLOCNBR; vertlocnum ++) {
    partloctab[vertlocnum] = proclocnum;          /* Vertices stay where they are */
    permgsttab[vertlocnum] = proclocnum * VERTLOCNBR + vertlocnum;
  }

  edgeloctab = (SCOTCH_Num *) mmap (NULL, (size_t) edgelocnbr * sizeof (SCOTCH_Num), PROT_NONE, /* Address space only */
                                    MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
  if (edgeloctab == (SCOTCH_Num *) MAP_FAILED) {  /* Test cannot run here */
    SCOTCH_errorPrint ("main: cannot reserve address space");
    MPI_Finalize ();
    exit (77);
  }

  if (SCOTCH_dgraphInit (&orggrafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph (1)");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphBuild (&orggrafdat, 0, VERTLOCNBR, VERTLOCNBR, vertloctab, NULL, NULL, NULL,
                          edgelocnbr, edgelocnbr, edgeloctab, NULL, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphInit (&redgrafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph (2)");
    exit (EXIT_FAILURE);
  }

  o = SCOTCH_dgraphRedist (&orggrafdat, partloctab, permgsttab, 0, 0, &redgrafdat);

  if (o == 0) {
    SCOTCH_errorPrint ("main: redistribution of " SCOTCH_NUMSTRING " arcs per process accepted", edgelocnbr);
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphExit (&redgrafdat);
  SCOTCH_dgraphExit (&orggrafdat);
  munmap (edgeloctab, (size_t) edgelocnbr * sizeof (SCOTCH_Num));

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
