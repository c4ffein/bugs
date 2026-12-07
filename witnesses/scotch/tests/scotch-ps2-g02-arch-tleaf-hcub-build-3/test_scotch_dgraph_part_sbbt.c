/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test bipartitions a distributed graph with a strategy the load
**  balance of which is enforced by the parallel exchange method, "x", and
**  gives its "sbbt" parameter (the number of sub-bits of the gain table)
**  the value of the command line, which the gain table cannot represent.
**  Such a value may be rejected, by the strategy parser or by the method,
**  or adjusted: all that is asked is that nothing undefined is computed
**  from it, which is for the sanitizers to tell, and that the parts are
**  valid if the partitioning succeeds.
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ptscotch.h"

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
  FILE *              fileptr;
  char                stratab[256];
#ifdef SCOTCH_PTHREAD
  int                 thrdreqlvl;
  int                 thrdprolvl;
#endif /* SCOTCH_PTHREAD */
  int                 o;

  SCOTCH_errorProg (argv[0]);

#ifdef SCOTCH_PTHREAD
  thrdreqlvl = MPI_THREAD_MULTIPLE;
  if (MPI_Init_thread (&argc, &argv, thrdreqlvl, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: Cannot initialize (1)");
    exit (EXIT_FAILURE);
  }
#else /* SCOTCH_PTHREAD */
  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: Cannot initialize (2)");
    exit (EXIT_FAILURE);
  }
#endif /* SCOTCH_PTHREAD */

  if ((argc != 3) || (strlen (argv[2]) > 16)) {
    SCOTCH_errorPrint ("usage: %s graph_file sbbt_value", argv[0]);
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

  sprintf (stratab, "r{sep=q{strat=h}x{sbbt=%s,bal=0}}", argv[2]); /* Sequential greedy bipartition, then parallel exchange */
  SCOTCH_stratInit (&stradat);
  o = SCOTCH_stratDgraphMap (&stradat, stratab);
  if (o == 0)                                     /* If strategy has not been rejected */
    o = SCOTCH_dgraphPart (&grafdat, 2, &stradat, partloctab);
  if (o == 0) {                                   /* If method has not rejected its parameter */
    for (vertlocnum = 0; vertlocnum < vertlocnbr; vertlocnum ++) {
      if ((partloctab[vertlocnum] < 0) || (partloctab[vertlocnum] > 1)) {
        SCOTCH_errorPrint ("main: invalid part " SCOTCH_NUMSTRING " with sbbt=%s", partloctab[vertlocnum], argv[2]);
        exit (EXIT_FAILURE);
      }
    }
  }

  SCOTCH_stratExit  (&stradat);
  SCOTCH_dgraphExit (&grafdat);
  free (partloctab);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
