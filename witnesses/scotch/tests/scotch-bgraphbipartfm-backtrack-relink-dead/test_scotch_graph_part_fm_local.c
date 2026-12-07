/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test bipartitions a graph of 15 vertices of load 1 and 10
**  weighted edges with the Gibbs-Poole-Stockmeyer method refined by the
**  Fiduccia-Mattheyses method ("gf"), and checks that the refinement
**  stopped on a local optimum: no vertex can be moved alone to the other
**  part so as to reduce the cut without increasing the load imbalance.
**
**  The strategy lets the parts differ by one vertex (parts of 7 and 8
**  vertices, either way, are within its tolerance) and sets no limit on
**  the number of passes.  The method therefore ends on a pass that found
**  no improvement, in which every frontier vertex was a candidate: a
**  vertex that still improves the cut, and that the balance lets move,
**  has been forgotten.
**
**  On this graph the first pass moves vertex 13 (kept), then 9 and 12
**  (undone).  Vertex 14, whose only neighbor is 12, is a frontier vertex
**  once these moves are undone.  The second pass ends with vertex 14 in
**  the first part, of 8 vertices, and vertex 12 in the second: moving 14
**  removes its edge from the cut and yields parts of 7 and 8 vertices.
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define VERTNBR                     15
#define EDGENBR                     10            /* Number of edges, not arcs */

static const SCOTCH_Num     edgedat[EDGENBR][3] = { /* End vertices and load of each edge */
  {  0,  4, 2 }, {  2,  3, 1 }, {  3,  8, 2 }, {  4,  6, 1 }, {  7, 10, 2 },
  {  8,  9, 2 }, {  9, 12, 2 }, {  9, 13, 2 }, { 10, 12, 2 }, { 12, 14, 1 } };

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          verttab[VERTNBR + 1];
  SCOTCH_Num          edgetab[2 * EDGENBR];
  SCOTCH_Num          edlotab[2 * EDGENBR];
  SCOTCH_Num          parttab[VERTNBR];
  SCOTCH_Num          loadtab[2];                 /* Number of vertices in each part   */
  SCOTCH_Num          gaintab[VERTNBR];           /* Change of the cut if vertex moves */
  SCOTCH_Num          cutval;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenum;
  SCOTCH_Num          edgeidx;

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s mapping_strategy", argv[0]);
    exit (EXIT_FAILURE);
  }

  for (vertnum = 0, edgenum = 0; vertnum < VERTNBR; vertnum ++) { /* Build the adjacency of each vertex */
    verttab[vertnum] = edgenum;
    for (edgeidx = 0; edgeidx < EDGENBR; edgeidx ++) {
      if (edgedat[edgeidx][0] == vertnum) {
        edgetab[edgenum]    = edgedat[edgeidx][1];
        edlotab[edgenum ++] = edgedat[edgeidx][2];
      }
      if (edgedat[edgeidx][1] == vertnum) {
        edgetab[edgenum]    = edgedat[edgeidx][0];
        edlotab[edgenum ++] = edgedat[edgeidx][2];
      }
    }
  }
  verttab[vertnum] = edgenum;

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, 0, VERTNBR, verttab, NULL, NULL, NULL, edgenum, edgetab, edlotab) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphCheck (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid graph");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratGraphMap (&stradat, argv[1]) != 0) {
    SCOTCH_errorPrint ("main: cannot set strategy");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_graphPart (&grafdat, 2, &stradat, parttab) != 0) {
    SCOTCH_errorPrint ("main: cannot partition graph");
    exit (EXIT_FAILURE);
  }

  SCOTCH_stratExit (&stradat);
  SCOTCH_graphExit (&grafdat);

  loadtab[0] =
  loadtab[1] = 0;
  for (vertnum = 0; vertnum < VERTNBR; vertnum ++) {
    if ((parttab[vertnum] < 0) || (parttab[vertnum] > 1)) {
      SCOTCH_errorPrint ("main: invalid part");
      exit (EXIT_FAILURE);
    }
    loadtab[parttab[vertnum]] ++;
    gaintab[vertnum] = 0;
  }
  for (edgeidx = 0, cutval = 0; edgeidx < EDGENBR; edgeidx ++) {
    SCOTCH_Num          gainval;                  /* What each end gains by moving alone */

    if (parttab[edgedat[edgeidx][0]] != parttab[edgedat[edgeidx][1]]) {
      cutval += edgedat[edgeidx][2];
      gainval = - edgedat[edgeidx][2];
    }
    else
      gainval = edgedat[edgeidx][2];
    gaintab[edgedat[edgeidx][0]] += gainval;
    gaintab[edgedat[edgeidx][1]] += gainval;
  }

  for (vertnum = 0; vertnum < VERTNBR; vertnum ++) {
    SCOTCH_Num          loaddlt;                  /* Load difference between parts after the move */

    loaddlt = (loadtab[parttab[vertnum]] - 1) - (loadtab[1 - parttab[vertnum]] + 1);
    if ((gaintab[vertnum] < 0) &&
        (labs ((long) loaddlt) <= labs ((long) (loadtab[0] - loadtab[1])))) {
      SCOTCH_errorPrint ("main: not a local optimum: moving vertex %ld alone from part %ld brings the cut from %ld to %ld, and the parts from %ld and %ld vertices to %ld and %ld",
                         (long) vertnum, (long) parttab[vertnum], (long) cutval, (long) (cutval + gaintab[vertnum]),
                         (long) loadtab[0], (long) loadtab[1],
                         (long) (loadtab[0] + 2 * parttab[vertnum] - 1), (long) (loadtab[1] - 2 * parttab[vertnum] + 1));
      exit (EXIT_FAILURE);
    }
  }

  exit (EXIT_SUCCESS);
}
