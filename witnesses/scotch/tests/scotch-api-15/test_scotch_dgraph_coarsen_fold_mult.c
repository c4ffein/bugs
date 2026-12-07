/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test coarsens and folds a small distributed graph with
**  SCOTCH_dgraphCoarsen(), giving it a multinode array to fill, as
**  test_scotch_dgraph_coarsen does, in the situations where the
**  library has no folded multinode array to copy into the array of
**  the user: on the processes that do not receive the folded graph,
**  and on all processes when the graph is not coarsened.
**
**  It checks the return value on every process and, when a coarse
**  graph is produced, that it is consistent and that the multinode
**  array holds fine vertex indices.
**
**  Usage: test_scotch_dgraph_coarsen_fold_mult path|ring extra coarnbr coarrat retval
**    extra   : 1 for one more vertex on the last process, else 0
**    coarnbr : minimum number of coarse vertices
**    coarrat : maximum contraction ratio
**    retval  : expected return value (0: coarsened, 1: not coarsened)
*/

#include <stdio.h>
#include <stdlib.h>
#include <mpi.h>

#include "ptscotch.h"
#include "../_common/test_dgraph_chain.h"

#define VERTNBR                     8             /* Vertices per process */

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 thrdprolvl;
  SCOTCH_Dgraph       finegrafdat;
  SCOTCH_Dgraph       coargrafdat;
  SCOTCH_Num *        vertloctab;
  SCOTCH_Num *        edgeloctab;
  SCOTCH_Num *        multloctab;
  SCOTCH_Num          multlocnum;
  SCOTCH_Num          baseval;
  SCOTCH_Num          finevertglbnbr;
  SCOTCH_Num          coarvertglbnbr;
  SCOTCH_Num          coarvertlocnbr;
  SCOTCH_Num          coarvertlocmax;
  SCOTCH_Num          coarvertlocsum;
  SCOTCH_Num          coarvertglbsum;
  int                 retval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if (argc != 6) {
    SCOTCH_errorPrint ("usage: %s path|ring extra coarnbr coarrat retval", argv[0]);
    exit (EXIT_FAILURE);
  }
  retval = atoi (argv[5]);

  proccomm = MPI_COMM_WORLD;

  if ((SCOTCH_dgraphInit (&finegrafdat, proccomm) != 0) ||
      (SCOTCH_dgraphInit (&coargrafdat, proccomm) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize graphs");
    exit (EXIT_FAILURE);
  }
  if (testDgraphChainBuild (&finegrafdat, proccomm, argv[1], 0, VERTNBR, atoi (argv[2]), &vertloctab, &edgeloctab) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  SCOTCH_dgraphData (&finegrafdat, &baseval, &finevertglbnbr, NULL, NULL, NULL, NULL, NULL, NULL,
                     NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);

  coarvertlocmax = SCOTCH_dgraphCoarsenVertLocMax (&finegrafdat, SCOTCH_COARSENFOLD); /* Prescribed size of multinode array */
  if ((multloctab = malloc ((coarvertlocmax * 2 + 1) * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: cannot allocate multinode array");
    exit (EXIT_FAILURE);
  }

  o = SCOTCH_dgraphCoarsen (&finegrafdat, (SCOTCH_Num) atol (argv[3]), atof (argv[4]), SCOTCH_COARSENFOLD, &coargrafdat, multloctab);
  if (o != retval) {
    SCOTCH_errorPrint ("main: SCOTCH_dgraphCoarsen returned %d instead of %d", o, retval);
    exit (EXIT_FAILURE);
  }

  if (o == 0) {                                   /* If a folded coarse graph was produced */
    SCOTCH_dgraphData (&coargrafdat, NULL, &coarvertglbnbr, &coarvertlocnbr, NULL, NULL, NULL, NULL, NULL,
                       NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);

    if ((coarvertglbnbr > 0) &&                   /* If this process received a part of it */
        (SCOTCH_dgraphCheck (&coargrafdat) != 0)) {
      SCOTCH_errorPrint ("main: invalid coarse graph");
      exit (EXIT_FAILURE);
    }
    if (coarvertlocnbr > coarvertlocmax) {
      SCOTCH_errorPrint ("main: invalid local multinode array size");
      exit (EXIT_FAILURE);
    }
    for (multlocnum = 0; multlocnum < (2 * coarvertlocnbr); multlocnum ++) {
      if ((multloctab[multlocnum] <  baseval) ||
          (multloctab[multlocnum] >= (baseval + finevertglbnbr))) {
        SCOTCH_errorPrint ("main: invalid multinode array");
        exit (EXIT_FAILURE);
      }
    }

    coarvertlocsum = coarvertlocnbr;              /* The processes hold the whole coarse graph together */
    if (MPI_Allreduce (&coarvertlocsum, &coarvertglbsum, 1, SCOTCH_NUM_MPI, MPI_SUM, proccomm) != MPI_SUCCESS) {
      SCOTCH_errorPrint ("main: communication error");
      exit (EXIT_FAILURE);
    }
    if ((coarvertglbsum <= 0) ||
        ((coarvertglbnbr > 0) && (coarvertglbnbr != coarvertglbsum))) {
      SCOTCH_errorPrint ("main: invalid coarse graph size");
      exit (EXIT_FAILURE);
    }
  }

  SCOTCH_dgraphExit (&coargrafdat);
  SCOTCH_dgraphExit (&finegrafdat);
  free (multloctab);
  free (edgeloctab);
  free (vertloctab);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
