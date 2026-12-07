/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a small mesh with SCOTCH_meshBuild(): two
**  triangles (elements 0 and 1) that share an edge, on four nodes
**  (vertices 2 to 5). With "load", the elements have loads 3 and 5;
**  with "noload", they have none.
**
**  It then builds the dual graph of the mesh with
**  SCOTCH_meshGraphDual(): one vertex per element, and an edge between
**  two elements that share two nodes. The graph must have two vertices
**  and one edge, and must be consistent (SCOTCH_graphCheck()): its
**  vertex load sum is the one of its vertex loads, or its number of
**  vertices if it has no vertex loads.
**
**  Usage: test_scotch_mesh_graph_dual_load load|noload
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define VELMNBR                     2
#define VNODNBR                     4
#define EDGENBR                     12

static SCOTCH_Num           verttab[VELMNBR + VNODNBR + 1] = { 0, 3, 6, 7, 9, 11, 12 };
static SCOTCH_Num           edgetab[EDGENBR] = { 2, 3, 4,    /* Element 0 */
                                                 3, 4, 5,    /* Element 1 */
                                                 0,          /* Node 2    */
                                                 0, 1,       /* Node 3    */
                                                 0, 1,       /* Node 4    */
                                                 1 };        /* Node 5    */
static SCOTCH_Num           velotab[VELMNBR] = { 3, 5 };

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Mesh         meshdat;
  SCOTCH_Graph        grafdat;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          edgenbr;
  SCOTCH_Num *        grafvelotab;
  SCOTCH_Num          velosum;
  int                 loadval;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 2) ||
      ((strcmp (argv[1], "load") != 0) && (strcmp (argv[1], "noload") != 0))) {
    SCOTCH_errorPrint ("usage: %s load|noload", argv[0]);
    exit (EXIT_FAILURE);
  }
  loadval = (strcmp (argv[1], "load") == 0);

  if ((SCOTCH_meshInit  (&meshdat) != 0) ||
      (SCOTCH_graphInit (&grafdat) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize mesh and graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshBuild (&meshdat, 0, VELMNBR, VELMNBR, VNODNBR, verttab, NULL,
                        (loadval != 0) ? velotab : NULL, NULL, NULL, EDGENBR, edgetab) != 0) {
    SCOTCH_errorPrint ("main: cannot build mesh");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshCheck (&meshdat) != 0) {
    SCOTCH_errorPrint ("main: invalid mesh");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_meshGraphDual (&meshdat, &grafdat, 2) != 0) {
    SCOTCH_errorPrint ("main: cannot build dual graph");
    exit (EXIT_FAILURE);
  }
  SCOTCH_graphData (&grafdat, NULL, &vertnbr, NULL, NULL, &grafvelotab, NULL, &edgenbr, NULL, NULL);
  if ((vertnbr != VELMNBR) || (edgenbr != 2)) {
    SCOTCH_errorPrint ("main: dual graph has %ld vertices and %ld arcs instead of %d and 2",
                       (long) vertnbr, (long) edgenbr, VELMNBR);
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphCheck (&grafdat) != 0) {
    SCOTCH_graphStat (&grafdat, NULL, NULL, &velosum, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
    SCOTCH_errorPrint ("main: dual graph of %s is not consistent: vertex load sum of %ld for %ld vertices %s",
                       (loadval != 0) ? "a mesh with element loads 3 and 5" : "a mesh without element loads",
                       (long) velosum, (long) vertnbr, (grafvelotab != NULL) ? "with loads" : "without loads");
    exit (EXIT_FAILURE);
  }

  SCOTCH_graphExit (&grafdat);
  SCOTCH_meshExit  (&meshdat);

  exit (EXIT_SUCCESS);
}
