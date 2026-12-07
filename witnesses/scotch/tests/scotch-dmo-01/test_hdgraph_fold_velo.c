/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test folds a distributed halo graph that has vertex loads
**  onto the first half of the processes with hdgraphFold(), as
**  parallel nested dissection does with each separated part, and
**  checks that every vertex of the folded graph has the load of the
**  vertex of the original graph that it comes from.
**
**  The graph is a ring. Each process holds the number of vertices
**  given for it on the command line, and the load of a vertex is its
**  global number plus one. With several times more vertices on the
**  last process than on the others, that process has to send its
**  vertices to more than one process.
**
**  usage: test_hdgraph_fold_velo number_of_vertices_of_process_0 [number_of_vertices_of_process_1 ...]
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/dgraph.h"
#include "../libscotch/hdgraph.h"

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
  int                 procnum;
  SCOTCH_Dgraph       orggrafdat;
  Dgraph *            orggrafptr;
  Hdgraph             orghgrfdat;
  Hdgraph             fldhgrfdat;
  SCOTCH_Num *        vertloctab;
  SCOTCH_Num *        veloloctab;
  SCOTCH_Num *        edgeloctab;
  SCOTCH_Num          vertglbnbr;
  SCOTCH_Num          vertglbmin;                 /* Global number of first local vertex */
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num          edgelocnbr;
  long                reduloctab[3];
  long                reduglbtab[3];
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }
  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  if (argc != (procglbnbr + 1)) {
    SCOTCH_errorPrint ("usage: %s number_of_vertices_of_process_0 [number_of_vertices_of_process_1 ...]", argv[0]);
    exit (EXIT_FAILURE);
  }
  for (procnum = 0, vertglbnbr = 0, vertglbmin = 0, vertlocnbr = 0; procnum < procglbnbr; procnum ++) {
    SCOTCH_Num          vertnbr;

    vertnbr = (SCOTCH_Num) atol (argv[procnum + 1]);
    if (procnum < proclocnum)
      vertglbmin += vertnbr;
    if (procnum == proclocnum)
      vertlocnbr = vertnbr;
    vertglbnbr += vertnbr;
  }

  if (((vertloctab = malloc ((vertlocnbr + 1)     * sizeof (SCOTCH_Num))) == NULL) ||
      ((veloloctab = malloc ((vertlocnbr + 1)     * sizeof (SCOTCH_Num))) == NULL) ||
      ((edgeloctab = malloc ((vertlocnbr * 2 + 1) * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertlocnum = 0, edgelocnbr = 0; vertlocnum < vertlocnbr; vertlocnum ++) { /* Build ring graph */
    SCOTCH_Num          vertglbnum;

    vertglbnum = vertglbmin + vertlocnum;
    vertloctab[vertlocnum] = edgelocnbr;
    veloloctab[vertlocnum] = vertglbnum + 1;      /* Every vertex has its own load */
    edgeloctab[edgelocnbr ++] = (vertglbnum + vertglbnbr - 1) % vertglbnbr;
    edgeloctab[edgelocnbr ++] = (vertglbnum + 1) % vertglbnbr;
  }
  vertloctab[vertlocnbr] = edgelocnbr;

  if (SCOTCH_dgraphInit (&orggrafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphBuild (&orggrafdat, 0, vertlocnbr, vertlocnbr, vertloctab, NULL, veloloctab, NULL,
                          edgelocnbr, edgelocnbr, edgeloctab, NULL, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphCheck (&orggrafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphGhst (&orggrafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot compute ghost edge array");
    exit (EXIT_FAILURE);
  }
  orggrafptr = (Dgraph *) &orggrafdat;

  orghgrfdat.s            = *orggrafptr;          /* Halo graph without halo, as built by SCOTCH_dgraphOrderCompute() */
  orghgrfdat.s.flagval   &= ~DGRAPHFREEALL;       /* Arrays belong to the original graph */
  orghgrfdat.s.edloloctax = NULL;
  orghgrfdat.s.vlblloctax = NULL;
  orghgrfdat.vhallocnbr   = 0;
  orghgrfdat.vhndloctax   = orghgrfdat.s.vendloctax;
  orghgrfdat.ehallocnbr   = 0;
  orghgrfdat.levlnum      = 0;
  orghgrfdat.contptr      = NULL;

  o = hdgraphFold (&orghgrfdat, 0, &fldhgrfdat);  /* Fold onto first half of the processes */

  reduloctab[0] = (o != 0) ? 1 : 0;
  reduloctab[1] =                                 /* Number of vertices of the folded graph */
  reduloctab[2] = 0;                              /* Number of vertices with a wrong load   */
  if ((o == 0) && (proclocnum < ((procglbnbr + 1) / 2))) { /* If process holds a part of the folded graph */
    Gnum                fldvertlocnum;

    reduloctab[1] = (long) fldhgrfdat.s.vertlocnbr;
    if ((fldhgrfdat.s.veloloctax == NULL) || (fldhgrfdat.s.vnumloctax == NULL)) {
      SCOTCH_errorPrint ("main: folded graph has no vertex loads or no vertex numbers");
      reduloctab[2] = 1;
    }
    else {
      for (fldvertlocnum = fldhgrfdat.s.baseval; fldvertlocnum < fldhgrfdat.s.vertlocnnd; fldvertlocnum ++) {
        Gnum                orgvertglbnum;        /* Vertex of the original graph that the folded vertex comes from */

        orgvertglbnum = fldhgrfdat.s.vnumloctax[fldvertlocnum];
        if (fldhgrfdat.s.veloloctax[fldvertlocnum] != (orgvertglbnum + 1)) {
          if (reduloctab[2] ++ == 0)
            SCOTCH_errorPrint ("main: vertex %ld has load %ld in the folded graph, instead of %ld",
                               (long) orgvertglbnum, (long) fldhgrfdat.s.veloloctax[fldvertlocnum], (long) (orgvertglbnum + 1));
        }
      }
    }
    hdgraphExit (&fldhgrfdat);
  }

  if (MPI_Allreduce (reduloctab, reduglbtab, 3, MPI_LONG, MPI_SUM, proccomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[0] != 0) {
    SCOTCH_errorPrint ("main: cannot fold graph");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[1] != (long) vertglbnbr) {
    SCOTCH_errorPrint ("main: folded graph has %ld vertices instead of %ld", reduglbtab[1], (long) vertglbnbr);
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[2] != 0) {
    if (proclocnum == 0)
      SCOTCH_errorPrint ("main: %ld vertices of %ld do not have their load in the folded graph", reduglbtab[2], (long) vertglbnbr);
    MPI_Finalize ();
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphExit (&orggrafdat);
  free (edgeloctab);
  free (veloloctab);
  free (vertloctab);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
