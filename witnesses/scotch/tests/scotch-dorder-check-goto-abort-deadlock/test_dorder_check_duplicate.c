/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks that dorderCheck() rejects, on all processes, a
**  distributed ordering in which a vertex appears twice.  It computes
**  an ordering of a distributed graph, checks it, then writes the
**  first vertex number of the graph into the first two slots of an
**  inverse permutation fragment held by process 0, and checks the
**  ordering again: dorderCheck() must return an error on every
**  process.  A dorderCheck() that leaves its exchange rounds on the
**  process which sees the duplicate, while the others go on, never
**  returns: the test then hangs.
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

#ifndef SCOTCH_PTSCOTCH
#define SCOTCH_PTSCOTCH
#endif /* SCOTCH_PTSCOTCH */

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/dgraph.h"
#include "../libscotch/order.h"
#include "../libscotch/dorder.h"

#include "ptscotch.h"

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
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Dordering    ordedat;
  SCOTCH_Strat        stradat;
  Dorder *            ordeptr;                    /* The ordering, as the library sees it */
  FILE *              fileptr;
  int                 thrdprolvl;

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
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);
  if (procglbnbr < 2) {
    SCOTCH_errorPrint ("main: at least two processes are needed");
    exit (EXIT_FAILURE);
  }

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

  SCOTCH_stratInit (&stradat);
  if (SCOTCH_stratDgraphOrder (&stradat, "s") != 0) { /* Simple ordering: every process keeps its vertices */
    SCOTCH_errorPrint ("main: cannot build strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphOrderInit (&grafdat, &ordedat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize ordering");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphOrderCompute (&grafdat, &ordedat, &stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot compute ordering");
    exit (EXIT_FAILURE);
  }

  ordeptr = (Dorder *) (void *) &ordedat;
  if (dorderCheck (ordeptr) != 0) {
    SCOTCH_errorPrint ("main: valid ordering rejected");
    exit (EXIT_FAILURE);
  }

  if (proclocnum == 0) {                          /* Make first vertex appear twice, on the process which checks its index */
    DorderLink *        linkptr;

    for (linkptr = ordeptr->linkdat.nextptr; linkptr != &ordeptr->linkdat; linkptr = linkptr->nextptr) {
      DorderCblk *        cblkptr;

      cblkptr = (DorderCblk *) linkptr;           /* TRICK: FIRST */
      if (((cblkptr->typeval & DORDERCBLKLEAF) != 0) &&
          (cblkptr->data.leaf.vnodlocnbr >= 2)) {
        cblkptr->data.leaf.periloctab[0] =
        cblkptr->data.leaf.periloctab[1] = ordeptr->baseval;
        break;
      }
    }
    if (linkptr == &ordeptr->linkdat) {
      SCOTCH_errorPrint ("main: no inverse permutation fragment to alter");
      exit (EXIT_FAILURE);
    }
  }

  if (dorderCheck (ordeptr) == 0) {               /* Hangs when the processes do not leave the check together */
    SCOTCH_errorPrint ("main: ordering with a duplicate vertex accepted");
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphOrderExit (&grafdat, &ordedat);
  SCOTCH_stratExit       (&stradat);
  SCOTCH_dgraphExit      (&grafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
