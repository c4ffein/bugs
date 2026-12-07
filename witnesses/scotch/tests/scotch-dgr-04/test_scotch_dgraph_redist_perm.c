/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test redistributes a distributed ring graph with
**  SCOTCH_dgraphRedist(), giving it the permutation array that the
**  routine otherwise computes by itself. All the vertices are sent to
**  the last process, first in their original order, then in reverse
**  order.
**
**  Whatever the order asked for, the redistributed graph must be
**  consistent, and must be the ring: the vertex that received number v
**  bears the label of the vertex it comes from and has, as neighbors,
**  the new numbers of the two ring neighbors of that vertex.
**
**  Usage: test_scotch_dgraph_redist_perm vertnbr baseval all|one
**    all : the ring is spread over all the processes
**    one : the first process holds the whole ring
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ptscotch.h"

/* New global number of the vertex of 0-based
** global index vertglbidx: the last process
** receives all the vertices, in the original
** order or in reverse order.
*/

static
SCOTCH_Num
testPerm (
const SCOTCH_Num            vertglbidx,
const SCOTCH_Num            vertglbnbr,
const SCOTCH_Num            baseval,
const int                   revrval)
{
  return (baseval + ((revrval != 0) ? (vertglbnbr - 1 - vertglbidx) : vertglbidx));
}

/* This routine builds the ring, redistributes it
** and checks the redistributed graph. It exits on
** error.
*/

static
void
testRedist (
MPI_Comm                    proccomm,
const SCOTCH_Num            vertglbnbr,
const SCOTCH_Num            baseval,
const int                   onehval,              /* Whether the first process holds all the vertices */
const int                   revrval)              /* Whether the vertices are sent in reverse order   */
{
  SCOTCH_Dgraph       orggrafdat;
  SCOTCH_Dgraph       redgrafdat;
  int                 procglbnbr;
  int                 proclocnum;
  SCOTCH_Num          vertglbbas;                 /* 0-based global index of first local vertex */
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num          vertgstnbr;
  SCOTCH_Num *        vertloctab;
  SCOTCH_Num *        edgeloctab;
  SCOTCH_Num *        partloctab;
  SCOTCH_Num *        permgsttab;
  SCOTCH_Num          redvertlocnbr;
  SCOTCH_Num          redvertlocnum;
  SCOTCH_Num *        redvertloctab;
  SCOTCH_Num *        redvendloctab;
  SCOTCH_Num *        redvlblloctab;
  SCOTCH_Num *        rededgeloctab;

  const char * const  permstr = (revrval != 0) ? "reversed" : "original";

  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  if (onehval != 0) {
    vertglbbas = (proclocnum == 0) ? 0 : vertglbnbr;
    vertlocnbr = (proclocnum == 0) ? vertglbnbr : 0;
  }
  else {
    vertglbbas = (vertglbnbr * proclocnum) / procglbnbr;
    vertlocnbr = (vertglbnbr * (proclocnum + 1)) / procglbnbr - vertglbbas;
  }

  if (((vertloctab = malloc ((vertlocnbr + 1)     * sizeof (SCOTCH_Num))) == NULL) ||
      ((edgeloctab = malloc ((vertlocnbr * 2 + 1) * sizeof (SCOTCH_Num))) == NULL) ||
      ((partloctab = malloc ((vertlocnbr + 1)     * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory (1)");
    exit (EXIT_FAILURE);
  }
  for (vertlocnum = 0; vertlocnum < vertlocnbr; vertlocnum ++) {
    SCOTCH_Num          vertglbidx;

    vertglbidx = vertglbbas + vertlocnum;
    vertloctab[vertlocnum]         = baseval + 2 * vertlocnum;
    edgeloctab[2 * vertlocnum]     = baseval + (vertglbidx + vertglbnbr - 1) % vertglbnbr;
    edgeloctab[2 * vertlocnum + 1] = baseval + (vertglbidx + 1) % vertglbnbr;
    partloctab[vertlocnum]         = procglbnbr - 1; /* All vertices go to the last process */
  }
  vertloctab[vertlocnbr] = baseval + 2 * vertlocnbr;

  if (SCOTCH_dgraphInit (&orggrafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph (1)");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphBuild (&orggrafdat, baseval, vertlocnbr, vertlocnbr, vertloctab, NULL, NULL, NULL,
                          2 * vertlocnbr, 2 * vertlocnbr, edgeloctab, NULL, NULL) != 0) {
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
  SCOTCH_dgraphData (&orggrafdat, NULL, NULL, NULL, NULL, &vertgstnbr, NULL, NULL, NULL, NULL,
                     NULL, NULL, NULL, NULL, NULL, NULL, NULL);

  if ((permgsttab = malloc ((vertgstnbr + 1) * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory (2)");
    exit (EXIT_FAILURE);
  }
  for (vertlocnum = 0; vertlocnum < vertlocnbr; vertlocnum ++)
    permgsttab[vertlocnum] = testPerm (vertglbbas + vertlocnum, vertglbnbr, baseval, revrval);
  if (SCOTCH_dgraphHalo (&orggrafdat, permgsttab, SCOTCH_NUM_MPI) != 0) { /* Ghost vertices get the new numbers given by their owners */
    SCOTCH_errorPrint ("main: cannot propagate permutation");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_dgraphInit (&redgrafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph (2)");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphRedist (&orggrafdat, partloctab, permgsttab, 0, 0, &redgrafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot redistribute graph (%s order)", permstr);
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphCheck (&redgrafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid redistributed graph (%s order)", permstr);
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphData (&redgrafdat, NULL, NULL, &redvertlocnbr, NULL, NULL, &redvertloctab, &redvendloctab, NULL, &redvlblloctab,
                     NULL, NULL, NULL, &rededgeloctab, NULL, NULL, NULL);
  if (redvertlocnbr != ((proclocnum == (procglbnbr - 1)) ? vertglbnbr : 0)) {
    SCOTCH_errorPrint ("main: invalid number of redistributed vertices (%s order)", permstr);
    exit (EXIT_FAILURE);
  }
  for (redvertlocnum = 0; redvertlocnum < redvertlocnbr; redvertlocnum ++) {
    SCOTCH_Num          vertglbidx;               /* Vertex of the ring which received this number */
    SCOTCH_Num          vertglbend0;              /* Expected new numbers of its two neighbors     */
    SCOTCH_Num          vertglbend1;
    SCOTCH_Num          edgelocnum;

    vertglbidx  = testPerm (redvertlocnum, vertglbnbr, baseval, revrval) - baseval; /* Permutation is its own inverse */
    vertglbend0 = testPerm ((vertglbidx + vertglbnbr - 1) % vertglbnbr, vertglbnbr, baseval, revrval);
    vertglbend1 = testPerm ((vertglbidx + 1) % vertglbnbr,              vertglbnbr, baseval, revrval);
    edgelocnum  = redvertloctab[redvertlocnum] - baseval;

    if (redvlblloctab[redvertlocnum] != (baseval + vertglbidx)) {
      SCOTCH_errorPrint ("main: vertex %ld of redistributed graph has label %ld instead of %ld (%s order)",
                         (long) (baseval + redvertlocnum), (long) redvlblloctab[redvertlocnum],
                         (long) (baseval + vertglbidx), permstr);
      exit (EXIT_FAILURE);
    }
    if (((redvendloctab[redvertlocnum] - redvertloctab[redvertlocnum]) != 2) ||
        (((rededgeloctab[edgelocnum] != vertglbend0) || (rededgeloctab[edgelocnum + 1] != vertglbend1)) &&
         ((rededgeloctab[edgelocnum] != vertglbend1) || (rededgeloctab[edgelocnum + 1] != vertglbend0)))) {
      SCOTCH_errorPrint ("main: vertex %ld of redistributed graph does not have neighbors %ld and %ld (%s order)",
                         (long) (baseval + redvertlocnum), (long) vertglbend0, (long) vertglbend1, permstr);
      exit (EXIT_FAILURE);
    }
  }

  SCOTCH_dgraphExit (&redgrafdat);
  SCOTCH_dgraphExit (&orggrafdat);
  free (permgsttab);
  free (partloctab);
  free (edgeloctab);
  free (vertloctab);
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Num          vertglbnbr;
  SCOTCH_Num          baseval;
  int                 onehval;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if ((argc != 4) ||
      ((strcmp (argv[3], "all") != 0) && (strcmp (argv[3], "one") != 0)) ||
      (atol (argv[1]) < 3)) {
    SCOTCH_errorPrint ("usage: %s vertnbr baseval all|one", argv[0]);
    exit (EXIT_FAILURE);
  }
  vertglbnbr = (SCOTCH_Num) atol (argv[1]);
  baseval    = (SCOTCH_Num) atol (argv[2]);
  onehval    = (strcmp (argv[3], "one") == 0);

  testRedist (MPI_COMM_WORLD, vertglbnbr, baseval, onehval, 0); /* Order that the routine computes when given no permutation */
  testRedist (MPI_COMM_WORLD, vertglbnbr, baseval, onehval, 1);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
