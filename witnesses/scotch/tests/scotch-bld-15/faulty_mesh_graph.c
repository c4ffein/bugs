/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  Wrapper for test_scotch_mesh_graph, linked with "--wrap" (see
**  ../_common/check_test_program_fault.sh): a SCOTCH_meshGraph() that
**  returns 0 and a graph which is not valid.
**
**  FAULT=edge : the first edge of the graph ends at a vertex that does
**               not exist
**  FAULT=none : nothing is changed
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

int                         __real_SCOTCH_meshGraph (const SCOTCH_Mesh * const, SCOTCH_Graph * const);

int
__wrap_SCOTCH_meshGraph (
const SCOTCH_Mesh * const   meshptr,
SCOTCH_Graph * const        grafptr)
{
  const char *        faultstr;
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          edgenbr;
  SCOTCH_Num *        edgetab;
  int                 o;

  o = __real_SCOTCH_meshGraph (meshptr, grafptr);

  faultstr = getenv ("FAULT");
  if ((o != 0) || (faultstr == NULL) || (strcmp (faultstr, "edge") != 0))
    return (o);

  SCOTCH_graphData (grafptr, &baseval, &vertnbr, NULL, NULL, NULL, NULL, &edgenbr, &edgetab, NULL);
  if (edgenbr < 1)
    return (o);

  edgetab[0] = baseval + vertnbr + 999999;        /* Far above the last vertex */
  fprintf (stderr, "FAULT: SCOTCH_meshGraph() returns a graph with an edge to a vertex that does not exist\n");

  return (o);
}
