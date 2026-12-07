/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  LD_PRELOAD shim: SCOTCH_graphSize() prints on the standard output the
**  number of vertices and the number of edges of the graph it is asked
**  about, whichever of the two the caller wants, then answers as the
**  library does.  What a program prints next about that graph can be
**  compared with this line.
*/

#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

void
SCOTCH_graphSize (
const SCOTCH_Graph * const  grafptr,
SCOTCH_Num * const          vertptr,
SCOTCH_Num * const          edgeptr)
{
  void                (* funcptr) (const SCOTCH_Graph * const, SCOTCH_Num * const, SCOTCH_Num * const);
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          edgenbr;

  funcptr = (void (*) (const SCOTCH_Graph * const, SCOTCH_Num * const, SCOTCH_Num * const)) dlsym (RTLD_NEXT, "SCOTCH_graphSize");
  if (funcptr == NULL) {
    fprintf (stderr, "graphsize: no SCOTCH_graphSize in the library\n");
    exit (EXIT_FAILURE);
  }

  funcptr (grafptr, &vertnbr, &edgenbr);
  printf ("graphsize: " SCOTCH_NUMSTRING " vertices and " SCOTCH_NUMSTRING " edges\n", vertnbr, edgenbr);

  if (vertptr != NULL)
    *vertptr = vertnbr;
  if (edgeptr != NULL)
    *edgeptr = edgenbr;
}
