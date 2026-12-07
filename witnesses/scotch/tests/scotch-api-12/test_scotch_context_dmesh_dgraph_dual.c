/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds the dual graph of a small distributed mesh with
**  SCOTCH_dmeshDgraphDual(), once into a distributed graph and once
**  into the handle that binds a distributed graph to a context. The
**  bound graph must be the same graph.
**
**  The mesh is a strip of triangles, two per process: element e has
**  nodes e, e + 1 and e + 2.
**
**  usage: test_scotch_context_dmesh_dgraph_dual
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

#include "ptscotch.h"

#define ELEMLOCNBR                  2             /* Number of elements per process */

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
  SCOTCH_Context      contdat;
  SCOTCH_Dmesh        meshdat;
  SCOTCH_Dgraph       grafdat;                    /* The graph                             */
  SCOTCH_Dgraph       bgrfdat;                    /* The handle that binds it to a context */
  SCOTCH_Dgraph       rgrfdat;                    /* Reference graph, never bound          */
  SCOTCH_Num          velmloctab[ELEMLOCNBR + 1];
  SCOTCH_Num          eelmloctab[ELEMLOCNBR * 3];
  SCOTCH_Num          velmlocnum;
  SCOTCH_Num          sizetab[4];
  SCOTCH_Num          rsiztab[4];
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

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  for (velmlocnum = 0; velmlocnum < ELEMLOCNBR; velmlocnum ++) { /* Build local part of the strip */
    SCOTCH_Num          velmglbnum;

    velmglbnum = (SCOTCH_Num) proclocnum * ELEMLOCNBR + velmlocnum;
    velmloctab[velmlocnum] = velmlocnum * 3;
    eelmloctab[velmlocnum * 3]     = velmglbnum;
    eelmloctab[velmlocnum * 3 + 1] = velmglbnum + 1;
    eelmloctab[velmlocnum * 3 + 2] = velmglbnum + 2;
  }
  velmloctab[ELEMLOCNBR] = ELEMLOCNBR * 3;

  if ((SCOTCH_contextInit (&contdat)           != 0) ||
      (SCOTCH_dmeshInit   (&meshdat, proccomm) != 0) ||
      (SCOTCH_dgraphInit  (&grafdat, proccomm) != 0) ||
      (SCOTCH_dgraphInit  (&rgrfdat, proccomm) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize structures");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dmeshBuildAdm (&meshdat, 0, ELEMLOCNBR, velmloctab, ELEMLOCNBR * 3, eelmloctab,
                            (SCOTCH_Num) procglbnbr * ELEMLOCNBR + 2) != 0) {
    SCOTCH_errorPrint ("main: cannot build mesh");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_dmeshDgraphDual (&meshdat, &rgrfdat, 1) != 0) { /* What the routine builds, given a graph */
    SCOTCH_errorPrint ("main: cannot build reference graph");
    exit (EXIT_FAILURE);
  }
  SCOTCH_dgraphSize (&rgrfdat, &rsiztab[0], &rsiztab[1], &rsiztab[2], &rsiztab[3]);
  if ((rsiztab[0] != (SCOTCH_Num) procglbnbr * ELEMLOCNBR) || (rsiztab[1] != ELEMLOCNBR) || (rsiztab[2] <= 0)) {
    SCOTCH_errorPrint ("main: invalid reference graph");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_contextBindDgraph (&contdat, &grafdat, &bgrfdat) != 0) {
    SCOTCH_errorPrint ("main: cannot bind graph to context");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dmeshDgraphDual (&meshdat, &bgrfdat, 1) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph through its bound handle");
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphSize (&grafdat, &sizetab[0], &sizetab[1], &sizetab[2], &sizetab[3]);
  if ((sizetab[0] != rsiztab[0]) || (sizetab[1] != rsiztab[1]) ||
      (sizetab[2] != rsiztab[2]) || (sizetab[3] != rsiztab[3])) {
    SCOTCH_errorPrint ("main: after SCOTCH_dmeshDgraphDual() on its bound handle, the graph has %ld vertices (%ld local) and %ld arcs (%ld local), not %ld (%ld) and %ld (%ld)",
                       (long) sizetab[0], (long) sizetab[1], (long) sizetab[2], (long) sizetab[3],
                       (long) rsiztab[0], (long) rsiztab[1], (long) rsiztab[2], (long) rsiztab[3]);
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphCheck (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid graph");
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphExit  (&rgrfdat);
  SCOTCH_dgraphExit  (&grafdat);
  SCOTCH_dmeshExit   (&meshdat);
  SCOTCH_contextExit (&contdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
