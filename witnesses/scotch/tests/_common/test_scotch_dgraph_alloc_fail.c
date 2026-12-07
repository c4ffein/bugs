/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls SCOTCH_dgraphBand(), SCOTCH_dgraphGrow() or
**  SCOTCH_dgraphCoarsen() on a small distributed graph while the
**  preloaded allocation shim (fishim.c) makes one memory allocation
**  of the library fail on one process, chosen by the environment
**  (FI_RANK, FI_NTH, FI_FROM).
**
**  Whatever the allocation that fails:
**  - the routine returns on every process: a process that waits
**    forever for a process that gave up makes the test time out;
**  - the processes agree: either all of them report an error, or
**    none does and the result is consistent;
**  - the arrays of the caller are left to the caller.
**
**  Usage: test_scotch_dgraph_alloc_fail band|grow|coarsen|coarsenfold path|ring|sparse baseval vertnbr [lastnum]
**    baseval : base value of the graph
**    vertnbr : number of vertices per process
**    lastnum : instead of FI_NTH, the allocation to fail counted from
**              the end of the call: -1 for the last one, -2 for the
**              one before. The routine is first called once without
**              failure, to count its allocations
*/

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mpi.h>

#include "ptscotch.h"
#include "../_common/fishim.h"
#include "../_common/test_dgraph_chain.h"

#define DISTVAL                     2             /* Width of the band, distance of growth */

/* This routine sets the input of the routine
** under test and calls it.
** It returns:
** - what the routine under test returns.
*/

static
int
testCall (
const int                   typeval,              /* 0: band; 1: growth; 2: coarsening  */
SCOTCH_Dgraph * const       grafptr,
SCOTCH_Dgraph * const       rsltgrafptr,          /* Band graph or coarse graph         */
SCOTCH_Num * const          worktab,              /* Array given to the routine to fill */
SCOTCH_Num * const          seedloctab,
const SCOTCH_Num            foldval,
const int                   proclocnum,
const long                  failnum)              /* Allocation to fail, as for fiArm() */
{
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertgstnbr;

  SCOTCH_dgraphData (grafptr, &baseval, NULL, &vertlocnbr, NULL, &vertgstnbr, NULL, NULL, NULL,
                     NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
  SCOTCH_randomReset ();                          /* Every call does the same */

  switch (typeval) {
    case 0 :                                      /* Frontier array, re-used as queue array: first local vertex */
      worktab[0] = baseval;

      fiArm (failnum);
      return (SCOTCH_dgraphBand (grafptr, 1, worktab, DISTVAL, rsltgrafptr));
    case 1 :                                      /* Part array: first and last local vertices are seeds of two colors */
      memset (worktab, ~0, vertgstnbr * sizeof (SCOTCH_Num));
      seedloctab[0] = baseval;
      seedloctab[1] = baseval + vertlocnbr - 1;
      worktab[0]              = 2 * proclocnum;
      worktab[vertlocnbr - 1] = 2 * proclocnum + 1;

      fiArm (failnum);
      return (SCOTCH_dgraphGrow (grafptr, 2, seedloctab, DISTVAL, worktab));
    default :                                     /* Multinode array, of prescribed size */
      fiArm (failnum);
      return (SCOTCH_dgraphCoarsen (grafptr, 2, 0.8, foldval, rsltgrafptr, worktab));
  }
}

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
  MPI_Comm            proccomm;                   /* Communicator of the graph: not the one of the checks */
  int                 procglbnbr;
  int                 proclocnum;
  int                 thrdprolvl;
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Dgraph       rsltgrafdat;                /* Band graph or coarse graph         */
  SCOTCH_Num *        vertloctab;
  SCOTCH_Num *        edgeloctab;
  SCOTCH_Num *        worktab;                    /* Array given to the routine to fill */
  SCOTCH_Num *        seedloctab;
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertglbnbr;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num          vertgstnbr;
  SCOTCH_Num          foldval;
  size_t              worksiz;
  long                lastnum;
  long                failnum;
  int                 reduloctab[3];
  int                 reduglbtab[3];
  int                 typeval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  seedloctab = NULL;
  typeval    = -1;
  foldval = SCOTCH_COARSENNONE;
  lastnum    = (argc == 6) ? atol (argv[5]) : 0;
  if (((argc == 5) || (argc == 6)) && (lastnum <= 0)) {
    if (strcmp (argv[1], "band") == 0)
      typeval = 0;
    else if (strcmp (argv[1], "grow") == 0)
      typeval = 1;
    else if (strcmp (argv[1], "coarsen") == 0)
      typeval = 2;
    else if (strcmp (argv[1], "coarsenfold") == 0) {
      typeval = 2;
      foldval = SCOTCH_COARSENFOLD;
    }
  }
  if (typeval < 0) {
    SCOTCH_errorPrint ("usage: %s band|grow|coarsen|coarsenfold path|ring|sparse baseval vertnbr [lastnum]", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (fiLoaded () == 0) {                         /* No allocation can fail without the shim */
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    MPI_Finalize ();
    exit (77);
  }

  if (MPI_Comm_dup (MPI_COMM_WORLD, &proccomm) != MPI_SUCCESS) { /* The checks never interfere with the communication of the library */
    SCOTCH_errorPrint ("main: cannot duplicate communicator");
    exit (EXIT_FAILURE);
  }
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  if ((SCOTCH_dgraphInit (&grafdat,     proccomm) != 0) ||
      (SCOTCH_dgraphInit (&rsltgrafdat, proccomm) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize graphs");
    exit (EXIT_FAILURE);
  }
  if (testDgraphChainBuild (&grafdat, proccomm, argv[2], (SCOTCH_Num) atol (argv[3]), (SCOTCH_Num) atol (argv[4]), 0, &vertloctab, &edgeloctab) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphGhst (&grafdat) != 0) {        /* So that the routine does not compute it itself */
    SCOTCH_errorPrint ("main: cannot compute ghost edge array");
    exit (EXIT_FAILURE);
  }
  SCOTCH_dgraphData (&grafdat, &baseval, &vertglbnbr, &vertlocnbr, NULL, &vertgstnbr, NULL, NULL, NULL,
                     NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);

  switch (typeval) {
    case 0 :                                      /* Frontier array, re-used as queue array */
      worksiz = vertlocnbr + 1;
      break;
    case 1 :                                      /* Part array; the seed array is re-used as queue array */
      worksiz = vertgstnbr + 1;
      if ((seedloctab = malloc ((vertlocnbr + 1) * sizeof (SCOTCH_Num))) == NULL) {
        SCOTCH_errorPrint ("main: cannot allocate seed array");
        exit (EXIT_FAILURE);
      }
      break;
    default :                                     /* Multinode array, of prescribed size */
      worksiz = SCOTCH_dgraphCoarsenVertLocMax (&grafdat, foldval) * 2 + 1;
      break;
  }
  if ((worktab = malloc (worksiz * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: cannot allocate work array");
    exit (EXIT_FAILURE);
  }

  failnum = -1;                                   /* The allocation that FI_NTH says */
  if (lastnum < 0) {                              /* Count the allocations of a call that succeeds */
    if (testCall (typeval, &grafdat, &rsltgrafdat, worktab, seedloctab, foldval, proclocnum, LONG_MAX) != 0) {
      SCOTCH_errorPrint ("main: %s failed", argv[1]);
      exit (EXIT_FAILURE);
    }
    fiDisarm ();
    failnum = (long) fi_seen + lastnum;           /* Negative on the processes where nothing is to fail */

    SCOTCH_dgraphExit (&rsltgrafdat);
    if (SCOTCH_dgraphInit (&rsltgrafdat, proccomm) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize graph");
      exit (EXIT_FAILURE);
    }
  }

  o = testCall (typeval, &grafdat, &rsltgrafdat, worktab, seedloctab, foldval, proclocnum, failnum);
  reduloctab[0] = fiDisarm ();                    /* Whether an allocation failed on this process */
  reduloctab[1] = (o != 0) ? 1 : 0;
  reduloctab[2] = (o == 0) ? 1 : 0;

  if (MPI_Allreduce (reduloctab, reduglbtab, 3, MPI_INT, MPI_MAX, MPI_COMM_WORLD) != MPI_SUCCESS) { /* Processes meet again, if all of them returned */
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[0] == 0) {                       /* Allocation to fail no longer exists: nothing was tested */
    SCOTCH_errorPrint ("main: no allocation failed");
    MPI_Finalize ();
    exit (77);
  }
  if ((reduglbtab[1] != 0) && (reduglbtab[2] != 0)) {
    SCOTCH_errorPrint ("main: %s returned %d here: an error on some processes and none on others", argv[1], o);
    exit (EXIT_FAILURE);
  }

  if (o == 0) {                                   /* The failure did no harm: the result must be right */
    SCOTCH_Num          rsltvertglbnbr;
    SCOTCH_Num          rsltvertlocnbr;

    SCOTCH_dgraphData (&rsltgrafdat, NULL, &rsltvertglbnbr, &rsltvertlocnbr, NULL, NULL, NULL, NULL, NULL,
                       NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
    switch (typeval) {
      case 0 :
        if (SCOTCH_dgraphCheck (&rsltgrafdat) != 0) {
          SCOTCH_errorPrint ("main: invalid band graph");
          exit (EXIT_FAILURE);
        }
        break;
      case 1 :
        for (vertlocnum = 0; vertlocnum < vertlocnbr; vertlocnum ++) {
          if ((worktab[vertlocnum] < -1) || (worktab[vertlocnum] >= (2 * procglbnbr))) {
            SCOTCH_errorPrint ("main: invalid part array");
            exit (EXIT_FAILURE);
          }
        }
        break;
      default :
        if ((rsltvertglbnbr > 0) &&               /* If this process holds a part of the coarse graph */
            (SCOTCH_dgraphCheck (&rsltgrafdat) != 0)) {
          SCOTCH_errorPrint ("main: invalid coarse graph");
          exit (EXIT_FAILURE);
        }
        for (vertlocnum = 0; vertlocnum < (2 * rsltvertlocnbr); vertlocnum ++) {
          if ((worktab[vertlocnum] < baseval) || (worktab[vertlocnum] >= (baseval + vertglbnbr))) {
            SCOTCH_errorPrint ("main: invalid multinode array");
            exit (EXIT_FAILURE);
          }
        }
        break;
    }
  }
  else if (typeval == 1) {                        /* The part array still belongs to the caller */
    if ((worktab[0] != (2 * proclocnum)) || (worktab[vertlocnbr - 1] != (2 * proclocnum + 1))) {
      SCOTCH_errorPrint ("main: seeds lost from part array");
      exit (EXIT_FAILURE);
    }
  }

  SCOTCH_dgraphExit (&rsltgrafdat);
  SCOTCH_dgraphExit (&grafdat);
  free (worktab);
  if (seedloctab != NULL)
    free (seedloctab);
  free (edgeloctab);
  free (vertloctab);

  MPI_Comm_free (&proccomm);
  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
