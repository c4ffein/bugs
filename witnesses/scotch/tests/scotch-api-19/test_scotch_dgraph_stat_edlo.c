/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a distributed path graph of four vertices three
**  times: without edge loads, with edge loads all equal to one, and with
**  edge loads 2, 5 and 3. It checks the edge load sum and average that
**  SCOTCH_dgraphStat() returns on every process: the first two graphs
**  are the same graph and must have the same sum, 3, and the sum of the
**  third is 10, each edge being counted once.
**
**  Usage: test_scotch_dgraph_stat_edlo
*/

#include <math.h>
#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

#include "ptscotch.h"

#define VERTGLBNBR                  4
#define EDGEGLBNBR                  6             /* Number of arcs */

static
void
dgraphStatEdlo (
const char * const          nameptr,              /* Name of the graph, for messages          */
const SCOTCH_Num * const    edloglbtab,           /* Load of each edge of the path, or NULL   */
const SCOTCH_Num            edlosumref,           /* Expected sum of edge loads               */
const double                edloavgref)           /* Expected average edge load               */
{
  MPI_Comm            proccomm;
  int                 procglbnbr;
  int                 proclocnum;
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Num          vertloctab[VERTGLBNBR + 1];
  SCOTCH_Num          edgeloctab[EDGEGLBNBR];
  SCOTCH_Num          edloloctab[EDGEGLBNBR];
  SCOTCH_Num          vertglbbas;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num          edgelocnbr;
  SCOTCH_Num          edlosum;
  double              edloavg;

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  vertglbbas = (VERTGLBNBR * proclocnum) / procglbnbr; /* Vertices are distributed by blocks */
  vertlocnbr = (VERTGLBNBR * (proclocnum + 1)) / procglbnbr - vertglbbas;
  for (vertlocnum = 0, edgelocnbr = 0; vertlocnum < vertlocnbr; vertlocnum ++) {
    SCOTCH_Num          vertglbnum;

    vertglbnum = vertglbbas + vertlocnum;
    vertloctab[vertlocnum] = edgelocnbr;
    if (vertglbnum > 0) {
      edloloctab[edgelocnbr]    = (edloglbtab != NULL) ? edloglbtab[vertglbnum - 1] : 1;
      edgeloctab[edgelocnbr ++] = vertglbnum - 1;
    }
    if (vertglbnum < (VERTGLBNBR - 1)) {
      edloloctab[edgelocnbr]    = (edloglbtab != NULL) ? edloglbtab[vertglbnum] : 1;
      edgeloctab[edgelocnbr ++] = vertglbnum + 1;
    }
  }
  vertloctab[vertlocnbr] = edgelocnbr;

  if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphBuild (&grafdat, 0, vertlocnbr, vertlocnbr, vertloctab, NULL, NULL, NULL,
                          edgelocnbr, edgelocnbr, edgeloctab, NULL, (edloglbtab != NULL) ? edloloctab : NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphCheck (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid graph");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_dgraphStat (&grafdat, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
                         NULL, NULL, &edlosum, &edloavg, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot compute graph statistics");
    exit (EXIT_FAILURE);
  }

  if (edlosum != edlosumref) {
    SCOTCH_errorPrint ("main: invalid edge load sum %s (%ld, should be %ld)", nameptr, (long) edlosum, (long) edlosumref);
    exit (EXIT_FAILURE);
  }
  if (fabs (edloavg - edloavgref) > 1e-9) {
    SCOTCH_errorPrint ("main: invalid average edge load %s (%f, should be %f)", nameptr, edloavg, edloavgref);
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphExit (&grafdat);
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
  SCOTCH_Num          edlooneglbtab[VERTGLBNBR - 1] = { 1, 1, 1 };
  SCOTCH_Num          edlowgtglbtab[VERTGLBNBR - 1] = { 2, 5, 3 }; /* Edges (0,1), (1,2), (2,3) */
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

  if (argc != 1) {
    SCOTCH_errorPrint ("usage: %s", argv[0]);
    exit (EXIT_FAILURE);
  }

  dgraphStatEdlo ("without edge loads",    NULL,          3,  1.0);
  dgraphStatEdlo ("with unit edge loads",  edlooneglbtab, 3,  1.0);
  dgraphStatEdlo ("with edge loads 2 5 3", edlowgtglbtab, 10, 10.0 / 3.0);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
