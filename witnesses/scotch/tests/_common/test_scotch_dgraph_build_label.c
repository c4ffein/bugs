/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a distributed ring graph with SCOTCH_dgraphBuild(),
**  each process holding four consecutive vertices, from vertex labels:
**  edge ends are given by label, and the build translates them into
**  global vertex numbers.
**
**  Usage: test_scotch_dgraph_build_label gaps|unknown|duplicate|shared
**    gaps      : valid graph, the edge array of which has one unused
**                slot after the edges of each vertex. Every edge end
**                must be translated, and the graph must be consistent
**    unknown   : one edge end of one process is a label that no vertex
**                bears
**    duplicate : two vertices of one process bear the same label
**    shared    : two vertices of two processes bear the same label
**  In the last three cases, SCOTCH_dgraphBuild() must return an error
**  on every process. A process that waits forever for the others makes
**  the test time out.
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ptscotch.h"

#define BASEVAL                     1
#define VERTLOCNBR                  4
#define EDGELOCNBR                  (2 * VERTLOCNBR)
#define EDGELOCSIZ                  (3 * VERTLOCNBR)

/* This routine gives the label of the vertex of
** un-based global index vertglbnum. Labels are not
** in the order of vertices. Vertex vertbadnum, if
** any, bears the label of vertex vertbadend.
*/

static
SCOTCH_Num
testLabel (
const SCOTCH_Num            vertglbnbr,
const SCOTCH_Num            vertglbnum,
const SCOTCH_Num            vertbadnum,
const SCOTCH_Num            vertbadend)
{
  return (10 * (vertglbnbr - ((vertglbnum == vertbadnum) ? vertbadend : vertglbnum)));
}

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 procglbnbr;
  int                 proclocnum;
  int                 procbadnum;                 /* Process which holds the invalid label */
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Num          vertglbnbr;
  SCOTCH_Num          vertbadnum;                 /* Vertex which bears the label of vertex vertbadend, if any */
  SCOTCH_Num          vertbadend;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num          vertloctab[VERTLOCNBR + 1];
  SCOTCH_Num          vendloctab[VERTLOCNBR];
  SCOTCH_Num          vlblloctab[VERTLOCNBR];
  SCOTCH_Num          edgelocsiz;
  SCOTCH_Num          edgelocnum;
  SCOTCH_Num          edgeloctab[EDGELOCSIZ];
  SCOTCH_Num          edgeglbtab[EDGELOCSIZ];     /* Edge ends that the build must yield */
  int                 gapsval;
  int                 reduloctab[2];
  int                 reduglbtab[2];
  int                 thrdprolvl;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if ((argc != 2) ||
      ((strcmp (argv[1], "gaps")      != 0) &&
       (strcmp (argv[1], "unknown")   != 0) &&
       (strcmp (argv[1], "duplicate") != 0) &&
       (strcmp (argv[1], "shared")    != 0))) {
    SCOTCH_errorPrint ("usage: %s gaps|unknown|duplicate|shared", argv[0]);
    exit (EXIT_FAILURE);
  }
  gapsval = (strcmp (argv[1], "gaps") == 0);

  MPI_Comm_size (MPI_COMM_WORLD, &procglbnbr);
  MPI_Comm_rank (MPI_COMM_WORLD, &proclocnum);
  if (MPI_Comm_dup (MPI_COMM_WORLD, &proccomm) != MPI_SUCCESS) { /* Graph does not share the communicator of the test */
    SCOTCH_errorPrint ("main: cannot duplicate communicator");
    exit (EXIT_FAILURE);
  }
  if (procglbnbr < 2) {
    SCOTCH_errorPrint ("main: at least two processes are needed");
    exit (EXIT_FAILURE);
  }
  procbadnum = procglbnbr / 2;

  vertglbnbr = VERTLOCNBR * procglbnbr;
  vertbadnum = -1;
  vertbadend = 0;
  if (strcmp (argv[1], "duplicate") == 0) {       /* Second vertex of process bears the label of the first one */
    vertbadnum = VERTLOCNBR * procbadnum + 1;
    vertbadend = VERTLOCNBR * procbadnum;
  }
  if (strcmp (argv[1], "shared") == 0) {          /* Second vertex of process bears the label of the second vertex of first process */
    vertbadnum = VERTLOCNBR * procbadnum + 1;
    vertbadend = 1;
  }

  for (vertlocnum = 0, edgelocnum = 0; vertlocnum < VERTLOCNBR; vertlocnum ++) {
    SCOTCH_Num          vertglbnum;               /* Un-based global indices of vertex and of its two neighbors */
    SCOTCH_Num          vertglbprv;
    SCOTCH_Num          vertglbnxt;

    vertglbnum = VERTLOCNBR * proclocnum + vertlocnum;
    vertglbprv = (vertglbnum + vertglbnbr - 1) % vertglbnbr;
    vertglbnxt = (vertglbnum + 1) % vertglbnbr;

    vlblloctab[vertlocnum] = testLabel (vertglbnbr, vertglbnum, vertbadnum, vertbadend);
    vertloctab[vertlocnum] = BASEVAL + edgelocnum;
    edgeglbtab[edgelocnum]    = BASEVAL + vertglbprv;
    edgeloctab[edgelocnum ++] = testLabel (vertglbnbr, vertglbprv, vertbadnum, vertbadend);
    edgeglbtab[edgelocnum]    = BASEVAL + vertglbnxt;
    edgeloctab[edgelocnum ++] = testLabel (vertglbnbr, vertglbnxt, vertbadnum, vertbadend);
    vendloctab[vertlocnum] = BASEVAL + edgelocnum;
    if (gapsval != 0)                             /* One unused slot after the edges of each vertex */
      edgeloctab[edgelocnum ++] = -1;
  }
  vertloctab[VERTLOCNBR] = BASEVAL + edgelocnum;
  edgelocsiz = edgelocnum;

  if ((strcmp (argv[1], "unknown") == 0) && (proclocnum == procbadnum))
    edgeloctab[1] = 5;                            /* No vertex bears this label */

  if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }

  o = SCOTCH_dgraphBuild (&grafdat, BASEVAL, VERTLOCNBR, VERTLOCNBR, vertloctab, (gapsval != 0) ? vendloctab : NULL, NULL, vlblloctab,
                          EDGELOCNBR, edgelocsiz, edgeloctab, NULL, NULL);
  reduloctab[0] = (o != 0) ? 1 : 0;
  reduloctab[1] = (o == 0) ? 1 : 0;
  if (MPI_Allreduce (reduloctab, reduglbtab, 2, MPI_INT, MPI_MAX, MPI_COMM_WORLD) != MPI_SUCCESS) { /* Processes meet again, if all of them returned */
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }
  if ((reduglbtab[0] != 0) && (reduglbtab[1] != 0)) {
    SCOTCH_errorPrint ("main: SCOTCH_dgraphBuild failed on some processes only");
    exit (EXIT_FAILURE);
  }

  if (gapsval != 0) {
    if (reduglbtab[0] != 0) {
      SCOTCH_errorPrint ("main: cannot build graph");
      exit (EXIT_FAILURE);
    }
    for (vertlocnum = 0; vertlocnum < VERTLOCNBR; vertlocnum ++) {
      for (edgelocnum = vertloctab[vertlocnum] - BASEVAL; edgelocnum < vendloctab[vertlocnum] - BASEVAL; edgelocnum ++) {
        if (edgeloctab[edgelocnum] != edgeglbtab[edgelocnum]) {
          SCOTCH_errorPrint ("main: edge %d of local vertex %d ends at %d instead of %d",
                             (int) (edgelocnum - (vertloctab[vertlocnum] - BASEVAL)), (int) vertlocnum,
                             (int) edgeloctab[edgelocnum], (int) edgeglbtab[edgelocnum]);
          exit (EXIT_FAILURE);
        }
      }
    }
    if (SCOTCH_dgraphCheck (&grafdat) != 0) {
      SCOTCH_errorPrint ("main: invalid graph");
      exit (EXIT_FAILURE);
    }
  }
  else if (reduglbtab[1] != 0) {
    SCOTCH_errorPrint ("main: graph built in spite of its %s vertex label", argv[1]);
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphExit (&grafdat);
  MPI_Comm_free (&proccomm);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
