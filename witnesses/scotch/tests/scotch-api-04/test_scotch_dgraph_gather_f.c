/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test gathers a distributed ring graph on the first process
**  through the Fortran interface of SCOTCH_dgraphGather(),
**  "scotchfdgraphgather", called as a Fortran compiler that appends an
**  underscore to external names does. Since there is no null reference
**  in Fortran, a process that is not the root says so by passing its
**  distributed graph in place of a centralized graph, as for
**  "scotchfdgraphscatter".
**
**  The gathering must succeed on every process, the root must hold the
**  whole graph, and the distributed graph must be left as it was.
**
**  usage: test_scotch_dgraph_gather_f
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

#include "ptscotch.h"
#include "../_common/test_dgraph_chain.h"

#define VERTLOCNBR                  5             /* Number of vertices per process */

void                        scotchfdgraphgather_ (SCOTCH_Dgraph * const, void * const, int * const);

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
  int                 procglbnbr;
  int                 proclocnum;
  SCOTCH_Dgraph       dgrfdat;
  SCOTCH_Graph        cgrfdat;
  SCOTCH_Num *        vertloctab;
  SCOTCH_Num *        edgeloctab;
  SCOTCH_Num          vertglbnbr;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          edgenbr;
  int                 revaval;
  int                 chekloctab[2];
  int                 chekglbtab[2];

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }
  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  if (SCOTCH_dgraphInit (&dgrfdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize distributed graph");
    exit (EXIT_FAILURE);
  }
  if (testDgraphChainBuild (&dgrfdat, proccomm, "ring", 0, VERTLOCNBR, 0, &vertloctab, &edgeloctab) != 0) {
    SCOTCH_errorPrint ("main: cannot build distributed graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphCheck (&dgrfdat) != 0) {
    SCOTCH_errorPrint ("main: invalid distributed graph");
    exit (EXIT_FAILURE);
  }
  vertglbnbr = (SCOTCH_Num) VERTLOCNBR * (SCOTCH_Num) procglbnbr;

  if (SCOTCH_graphInit (&cgrfdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize centralized graph");
    exit (EXIT_FAILURE);
  }

  revaval = -1;
  if (proclocnum == 0)                            /* First process is the root */
    scotchfdgraphgather_ (&dgrfdat, &cgrfdat, &revaval);
  else                                            /* Others have no centralized graph: the Fortran way to say so */
    scotchfdgraphgather_ (&dgrfdat, &dgrfdat, &revaval);

  chekloctab[0] = (revaval != 0) ? 1 : 0;
  chekloctab[1] = 0;
  if (proclocnum == 0) {
    if (revaval == 0) {
      if (SCOTCH_graphCheck (&cgrfdat) != 0) {
        SCOTCH_errorPrint ("main: invalid centralized graph");
        chekloctab[1] = 1;
      }
      else {
        SCOTCH_graphSize (&cgrfdat, &vertnbr, &edgenbr);
        if ((vertnbr != vertglbnbr) || (edgenbr != (2 * vertglbnbr))) {
          SCOTCH_errorPrint ("main: centralized graph has %ld vertices and %ld arcs, should have %ld and %ld",
                             (long) vertnbr, (long) edgenbr, (long) vertglbnbr, (long) (2 * vertglbnbr));
          chekloctab[1] = 1;
        }
      }
    }
  }
  if (MPI_Allreduce (chekloctab, chekglbtab, 2, MPI_INT, MPI_SUM, proccomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }
  if (chekglbtab[0] != 0) {
    SCOTCH_errorPrint ("main: scotchfdgraphgather failed on %d of %d processes", chekglbtab[0], procglbnbr);
    exit (EXIT_FAILURE);
  }
  if (chekglbtab[1] != 0)                         /* Root process said why */
    exit (EXIT_FAILURE);

  if (SCOTCH_dgraphCheck (&dgrfdat) != 0) {       /* Distributed graph is only read */
    SCOTCH_errorPrint ("main: distributed graph no longer valid after gathering");
    exit (EXIT_FAILURE);
  }

  SCOTCH_graphExit  (&cgrfdat);
  SCOTCH_dgraphExit (&dgrfdat);
  free (edgeloctab);
  free (vertloctab);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
