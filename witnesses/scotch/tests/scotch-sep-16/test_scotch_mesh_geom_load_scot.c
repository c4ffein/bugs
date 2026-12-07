/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a mesh of two triangles that share an edge, loads
**  the geometry of its four nodes with SCOTCH_meshGeomLoadScot(), and
**  checks either that every node got the coordinates of the line of the
**  geometry file that bears its name, or that the geometry has the
**  dimension of the file. A geometry file names a node by its label
**  or, in a mesh without labels, by its number, as
**  SCOTCH_meshGeomSaveScot() writes it.
**
**  The mesh is built by the program, in one of three layouts, and the
**  routine is given the geometry stream only: it reads a mesh when
**  given a mesh stream.
**
**  usage: test_scotch_mesh_geom_load_scot layout check geometry_file
**    layout        : nodes_first (nodes 0 to 3, elements 4 and 5),
**                    elements_first (elements 0 and 1, nodes 2 to 5), or
**                    labels (elements first, labeled 100 and 101, nodes
**                    labeled 200 to 203)
**    check         : coordinates or dimension
**    geometry_file : of dimension 2, where the node of rank i among
**                    the nodes is at (i, 10 + i)
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define DIMNNBR                     2
#define VELMNBR                     2
#define VNODNBR                     4
#define EDGENBR                     12

static SCOTCH_Num           nfsverttab[VELMNBR + VNODNBR + 1] = { 0, 1, 3, 5, 6, 9, 12 }; /* Nodes first */
static SCOTCH_Num           nfsedgetab[EDGENBR]               = { 4,  4, 5,  4, 5,  5,  0, 1, 2,  1, 2, 3 };
static SCOTCH_Num           efsverttab[VELMNBR + VNODNBR + 1] = { 0, 3, 6, 7, 9, 11, 12 }; /* Elements first */
static SCOTCH_Num           efsedgetab[EDGENBR]               = { 2, 3, 4,  3, 4, 5,  0,  0, 1,  0, 1,  1 };
static SCOTCH_Num           efsvlbltab[VELMNBR + VNODNBR]     = { 100, 101,  200, 201, 202, 203 };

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
  SCOTCH_Geom         geomdat;
  SCOTCH_Num          dimnnbr;
  double *            geomtab;
  FILE *              fileptr;
  int                 vnodnum;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 4) ||
      ((strcmp (argv[2], "coordinates") != 0) && (strcmp (argv[2], "dimension") != 0))) {
    SCOTCH_errorPrint ("usage: %s nodes_first|elements_first|labels coordinates|dimension geometry_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  if ((SCOTCH_meshInit (&meshdat) != 0) ||
      (SCOTCH_geomInit (&geomdat) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize structures");
    exit (EXIT_FAILURE);
  }

  if (strcmp (argv[1], "nodes_first") == 0)
    o = SCOTCH_meshBuild (&meshdat, VNODNBR, 0, VELMNBR, VNODNBR, nfsverttab, NULL, NULL, NULL, NULL, EDGENBR, nfsedgetab);
  else if (strcmp (argv[1], "elements_first") == 0)
    o = SCOTCH_meshBuild (&meshdat, 0, VELMNBR, VELMNBR, VNODNBR, efsverttab, NULL, NULL, NULL, NULL, EDGENBR, efsedgetab);
  else if (strcmp (argv[1], "labels") == 0)
    o = SCOTCH_meshBuild (&meshdat, 0, VELMNBR, VELMNBR, VNODNBR, efsverttab, NULL, NULL, NULL, efsvlbltab, EDGENBR, efsedgetab);
  else {
    SCOTCH_errorPrint ("main: unknown layout");
    exit (EXIT_FAILURE);
  }
  if ((o != 0) || (SCOTCH_meshCheck (&meshdat) != 0)) {
    SCOTCH_errorPrint ("main: cannot build mesh");
    exit (EXIT_FAILURE);
  }

  if ((fileptr = fopen (argv[3], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  o = SCOTCH_meshGeomLoadScot (&meshdat, &geomdat, NULL, fileptr, NULL);
  fclose (fileptr);
  if (o != 0) {
    SCOTCH_errorPrint ("main: cannot load the geometry of the nodes of a mesh of layout \"%s\"", argv[1]);
    exit (EXIT_FAILURE);
  }

  SCOTCH_geomData (&geomdat, &dimnnbr, &geomtab);
  if (geomtab == NULL) {
    SCOTCH_errorPrint ("main: no geometry loaded");
    exit (EXIT_FAILURE);
  }
  if (strcmp (argv[2], "dimension") == 0) {
    if (dimnnbr != DIMNNBR) {
      SCOTCH_errorPrint ("main: loaded geometry is of dimension %ld, not %d", (long) dimnnbr, DIMNNBR);
      exit (EXIT_FAILURE);
    }
  }
  else {
    for (vnodnum = 0; vnodnum < VNODNBR; vnodnum ++) {
      if ((geomtab[vnodnum * DIMNNBR]     != (double) vnodnum) ||
          (geomtab[vnodnum * DIMNNBR + 1] != (double) (10 + vnodnum))) {
        SCOTCH_errorPrint ("main: node of rank %d is at (%g,%g), not (%d,%d)",
                           vnodnum, geomtab[vnodnum * DIMNNBR], geomtab[vnodnum * DIMNNBR + 1], vnodnum, 10 + vnodnum);
        exit (EXIT_FAILURE);
      }
    }
  }

  SCOTCH_geomExit (&geomdat);
  SCOTCH_meshExit (&meshdat);

  exit (EXIT_SUCCESS);
}
