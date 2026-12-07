/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test makes every memory allocation of a routine that builds a
**  graph fail in turn, and checks that each failure is reported and
**  that the graph can then be freed with SCOTCH_graphExit(), as a
**  caller that frees all that it initialized does. The memory errors
**  of a faulty error path (an array freed twice) are for the
**  sanitizers, or for the C library, to catch.
**
**  usage: test_graph_build_alloc load graph_file
**         test_graph_build_alloc chaco chaco_graph_file
**         test_graph_build_alloc dual|nodal mesh_file
**    load  : SCOTCH_graphLoad()
**    chaco : SCOTCH_graphGeomLoadChac()
**    dual  : SCOTCH_meshGraphDual(), of the mesh of the file
**    nodal : SCOTCH_meshGraph(), of the mesh of the file
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"
#include "../_common/fishim.h"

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
  SCOTCH_Mesh         meshdat;
  SCOTCH_Graph        grafdat;
  SCOTCH_Geom         geomdat;
  FILE *              fileptr;
  long                failnum;
  int                 typeval;
  int                 failflag;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  typeval = -1;
  if (argc == 3) {
    if (strcmp (argv[1], "load") == 0)
      typeval = 0;
    else if (strcmp (argv[1], "chaco") == 0)
      typeval = 1;
    else if (strcmp (argv[1], "dual") == 0)
      typeval = 2;
    else if (strcmp (argv[1], "nodal") == 0)
      typeval = 3;
  }
  if (typeval < 0) {
    SCOTCH_errorPrint ("usage: %s load|chaco|dual|nodal file", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (fiLoaded () == 0) {
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    exit (77);
  }

  if ((fileptr = fopen (argv[2], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (typeval >= 2) {                             /* The mesh is loaded once */
    if ((SCOTCH_meshInit (&meshdat) != 0) ||
        (SCOTCH_meshLoad (&meshdat, fileptr, -1) != 0)) {
      SCOTCH_errorPrint ("main: cannot load mesh");
      exit (EXIT_FAILURE);
    }
  }

  for (failnum = 0; ; failnum ++) {
    if ((SCOTCH_graphInit (&grafdat) != 0) ||
        (SCOTCH_geomInit  (&geomdat) != 0)) {
      SCOTCH_errorPrint ("main: cannot initialize graph");
      exit (EXIT_FAILURE);
    }
    rewind (fileptr);

    fiArm (failnum);
    switch (typeval) {
      case 0 :
        o = SCOTCH_graphLoad (&grafdat, fileptr, -1, 0);
        break;
      case 1 :
        o = SCOTCH_graphGeomLoadChac (&grafdat, &geomdat, fileptr, NULL, NULL);
        break;
      case 2 :
        o = SCOTCH_meshGraphDual (&meshdat, &grafdat, 1);
        break;
      default :
        o = SCOTCH_meshGraph (&meshdat, &grafdat);
        break;
    }
    failflag = fiDisarm ();

    if ((failflag != 0) && (o == 0)) {
      SCOTCH_errorPrint ("main: failure of allocation %ld not reported", failnum);
      exit (EXIT_FAILURE);
    }
    if ((failflag == 0) && ((o != 0) || (SCOTCH_graphCheck (&grafdat) != 0))) {
      SCOTCH_errorPrint ("main: cannot build graph");
      exit (EXIT_FAILURE);
    }

    SCOTCH_geomExit  (&geomdat);
    SCOTCH_graphExit (&grafdat);                  /* Whether the graph was built or not */

    if (failflag == 0)                            /* No allocation left to fail */
      break;
  }
  if (failnum < 2) {                              /* The vertex array and the edge array, at least */
    SCOTCH_errorPrint ("main: only %ld allocations were made to fail", failnum);
    exit (77);
  }

  if (typeval >= 2)
    SCOTCH_meshExit (&meshdat);
  fclose (fileptr);

  exit (EXIT_SUCCESS);
}
