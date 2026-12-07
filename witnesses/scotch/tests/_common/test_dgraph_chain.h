/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  A small distributed graph built in memory, for the tests of the
**  parallel routines that need a given distribution: every process
**  holds the same number of consecutive vertices, linked as a chain.
**
**    path   : one path through all the vertices of all the processes
**    ring   : the same, closed
**    sparse : one path per process, and one edge between the last
**             vertex of process 0 and the first vertex of process 1:
**             on four processes and more, so few processes are
**             neighbors that the library uses point-to-point
**             communication instead of collective communication
**
**  With extraval set, the last process holds one more vertex.
*/

#ifndef TEST_DGRAPH_CHAIN_H
#define TEST_DGRAPH_CHAIN_H

#include <stdlib.h>
#include <string.h>
#include <mpi.h>

#include "ptscotch.h"

/* This routine builds the graph. The vertex and
** edge arrays that it allocates belong to the
** caller, which frees them after the graph.
** It returns:
** - 0   : on success.
** - !0  : on error.
*/

static
int
testDgraphChainBuild (
SCOTCH_Dgraph * const       grafptr,              /* Graph to build, already initialized */
MPI_Comm                    proccomm,             /* Communicator of the graph           */
const char * const          typestr,              /* "path", "ring" or "sparse"          */
const SCOTCH_Num            baseval,
const SCOTCH_Num            vertnbr,              /* Number of vertices per process      */
const int                   extraval,             /* One more vertex on the last process */
SCOTCH_Num ** const         vertlocptr,
SCOTCH_Num ** const         edgelocptr)
{
  SCOTCH_Num *        vertloctab;
  SCOTCH_Num *        edgeloctab;
  SCOTCH_Num          vertglbnbr;
  SCOTCH_Num          vertglbmin;                 /* Un-based global number of first local vertex */
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num          edgelocnbr;
  int                 procglbnbr;
  int                 proclocnum;
  int                 typeval;

  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  if (strcmp (typestr, "path") == 0)
    typeval = 0;
  else if (strcmp (typestr, "ring") == 0)
    typeval = 1;
  else if (strcmp (typestr, "sparse") == 0)
    typeval = 2;
  else
    return (1);

  vertglbnbr = vertnbr * procglbnbr + ((extraval != 0) ? 1 : 0);
  vertglbmin = vertnbr * proclocnum;
  vertlocnbr = vertnbr + (((extraval != 0) && (proclocnum == (procglbnbr - 1))) ? 1 : 0);

  if (((vertloctab = malloc ((vertlocnbr + 1)     * sizeof (SCOTCH_Num))) == NULL) ||
      ((edgeloctab = malloc ((vertlocnbr * 2 + 1) * sizeof (SCOTCH_Num))) == NULL))
    return (1);

  for (vertlocnum = 0, edgelocnbr = 0; vertlocnum < vertlocnbr; vertlocnum ++) {
    SCOTCH_Num          vertglbnum;

    vertglbnum = vertglbmin + vertlocnum;
    vertloctab[vertlocnum] = baseval + edgelocnbr;
    switch (typeval) {
      case 0 :                                    /* Path */
        if (vertglbnum > 0)
          edgeloctab[edgelocnbr ++] = baseval + vertglbnum - 1;
        if (vertglbnum < (vertglbnbr - 1))
          edgeloctab[edgelocnbr ++] = baseval + vertglbnum + 1;
        break;
      case 1 :                                    /* Ring */
        edgeloctab[edgelocnbr ++] = baseval + (vertglbnum + vertglbnbr - 1) % vertglbnbr;
        edgeloctab[edgelocnbr ++] = baseval + (vertglbnum + 1) % vertglbnbr;
        break;
      default :                                   /* Sparse */
        if (vertlocnum > 0)
          edgeloctab[edgelocnbr ++] = baseval + vertglbnum - 1;
        if (vertlocnum < (vertlocnbr - 1))
          edgeloctab[edgelocnbr ++] = baseval + vertglbnum + 1;
        if ((proclocnum == 0) && (procglbnbr > 1) && (vertlocnum == (vertlocnbr - 1)))
          edgeloctab[edgelocnbr ++] = baseval + vertglbnum + 1;
        if ((proclocnum == 1) && (vertlocnum == 0))
          edgeloctab[edgelocnbr ++] = baseval + vertglbnum - 1;
        break;
    }
  }
  vertloctab[vertlocnbr] = baseval + edgelocnbr;

  *vertlocptr = vertloctab;
  *edgelocptr = edgeloctab;

  return (SCOTCH_dgraphBuild (grafptr, baseval, vertlocnbr, vertlocnbr, vertloctab, NULL, NULL, NULL,
                              edgelocnbr, edgelocnbr, edgeloctab, NULL, NULL));
}

#endif /* TEST_DGRAPH_CHAIN_H */
