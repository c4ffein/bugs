/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks dgraphMatchCheck() on a path of three vertices held
**  by one process, for the base value given on the command line.
**
**  A complete matching (the first two vertices mated, the last one
**  mated with itself) must be accepted. The same matching with the last
**  vertex left unmated must be refused, whatever the base value.
**
**  Usage: test_dgraph_match_check baseval
*/

#include <mpi.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/dgraph.h"
#include "../libscotch/dgraph_coarsen.h"
#include "../libscotch/dgraph_match.h"

#include "ptscotch.h"

#define VERTLOCNBR                  3
#define EDGELOCNBR                  4

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Dgraph       grafdat;
  DgraphMatchData     matedat;
  DgraphCoarsenMulti  multloctab[2];
  SCOTCH_Num          vertloctab[VERTLOCNBR + 1];
  SCOTCH_Num          edgeloctab[EDGELOCNBR];
  Gnum                mategsttab[VERTLOCNBR];
  int                 nsndidxtab[1];
  int                 vsnddsptab[2];
  SCOTCH_Num          baseval;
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

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s baseval", argv[0]);
    exit (EXIT_FAILURE);
  }
  baseval = (SCOTCH_Num) atoi (argv[1]);

  vertloctab[0] = baseval;                        /* Path of three vertices */
  vertloctab[1] = baseval + 1;
  vertloctab[2] = baseval + 3;
  vertloctab[3] = baseval + 4;
  edgeloctab[0] = baseval + 1;
  edgeloctab[1] = baseval;
  edgeloctab[2] = baseval + 2;
  edgeloctab[3] = baseval + 1;

  if (SCOTCH_dgraphInit (&grafdat, MPI_COMM_SELF) != 0) { /* All vertices on this process */
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphBuild (&grafdat, baseval, VERTLOCNBR, VERTLOCNBR, vertloctab, NULL, NULL, NULL,
                          EDGELOCNBR, EDGELOCNBR, edgeloctab, NULL, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphGhst (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot compute ghost edge array");
    exit (EXIT_FAILURE);
  }

  memSet (&matedat, 0, sizeof (DgraphMatchData)); /* What dgraphMatchCheck() reads of a matching without remote mates */
  nsndidxtab[0] = 0;
  vsnddsptab[0] =
  vsnddsptab[1] = 0;
  matedat.c.finegrafptr = (Dgraph *) (void *) &grafdat;
  matedat.c.multloctab  = multloctab;
  matedat.c.nsndidxtab  = nsndidxtab;
  matedat.c.vsnddsptab  = vsnddsptab;
  matedat.mategsttax    = mategsttab - baseval;

  mategsttab[0] = baseval + 1;                    /* First two vertices are mated */
  mategsttab[1] = baseval;
  multloctab[0].vertglbnum[0] = baseval;
  multloctab[0].vertglbnum[1] = baseval + 1;

  mategsttab[2] = baseval + 2;                    /* Last vertex is mated with itself */
  multloctab[1].vertglbnum[0] =
  multloctab[1].vertglbnum[1] = baseval + 2;
  matedat.c.multlocnbr = 2;
  if (dgraphMatchCheck (&matedat) != 0) {
    SCOTCH_errorPrint ("main: complete matching refused");
    exit (EXIT_FAILURE);
  }

  mategsttab[2] = -1;                             /* Last vertex is not mated */
  matedat.c.multlocnbr = 1;
  if (dgraphMatchCheck (&matedat) == 0) {
    SCOTCH_errorPrint ("main: matching accepted while vertex %d is not mated", (int) (baseval + 2));
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphExit (&grafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
