/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads a graph without vertex labels and its geometry file
**  with SCOTCH_graphGeomLoadScot(), and checks that every vertex got the
**  coordinates of the line of the geometry file that bears its number.
**  The vertices of a graph without labels are numbered from its base
**  value, which is how SCOTCH_graphGeomSaveScot() names them.
**
**  usage: test_scotch_graph_geom_load_scot_base graph_file geometry_file
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Geom         geomdat;
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num *        vlbltab;
  SCOTCH_Num          dimntmp;                    /* Not looked at: another matter */
  double *            geomtab;
  FILE *              grafptr;
  FILE *              geomptr;
  long                dimnnbr;                    /* What the geometry file says */
  long                coornbr;
  long                coornum;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s graph_file geometry_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  if ((SCOTCH_graphInit (&grafdat) != 0) ||
      (SCOTCH_geomInit  (&geomdat) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize structures");
    exit (EXIT_FAILURE);
  }
  if (((grafptr = fopen (argv[1], "r")) == NULL) ||
      ((geomptr = fopen (argv[2], "r")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open files");
    exit (EXIT_FAILURE);
  }

  o = SCOTCH_graphGeomLoadScot (&grafdat, &geomdat, grafptr, geomptr, NULL);
  fclose (grafptr);

  SCOTCH_graphData (&grafdat, &baseval, &vertnbr, NULL, NULL, NULL, &vlbltab, NULL, NULL, NULL);
  if (o != 0) {
    SCOTCH_errorPrint ("main: cannot load the geometry of a graph without labels, of base %ld", (long) baseval);
    exit (EXIT_FAILURE);
  }
  if (vlbltab != NULL) {
    SCOTCH_errorPrint ("main: graph must not have vertex labels");
    exit (EXIT_FAILURE);
  }
  SCOTCH_geomData (&geomdat, &dimntmp, &geomtab);
  if (geomtab == NULL) {
    SCOTCH_errorPrint ("main: no geometry loaded");
    exit (EXIT_FAILURE);
  }

  rewind (geomptr);                               /* Read the geometry file again */
  if ((fscanf (geomptr, "%ld%ld", &dimnnbr, &coornbr) != 2) ||
      (dimnnbr < 1) || (dimnnbr > 3) || (coornbr != (long) vertnbr)) {
    SCOTCH_errorPrint ("main: invalid geometry file (1)");
    exit (EXIT_FAILURE);
  }
  for (coornum = 0; coornum < coornbr; coornum ++) {
    long                vertnum;                  /* Number of the vertex, from the base value */
    long                dimnnum;

    if (fscanf (geomptr, "%ld", &vertnum) != 1) {
      SCOTCH_errorPrint ("main: invalid geometry file (2)");
      exit (EXIT_FAILURE);
    }
    if ((vertnum < (long) baseval) || (vertnum >= (long) (baseval + vertnbr))) {
      SCOTCH_errorPrint ("main: geometry file names vertex %ld, which the graph does not have", vertnum);
      exit (EXIT_FAILURE);
    }
    for (dimnnum = 0; dimnnum < dimnnbr; dimnnum ++) {
      double              coorval;

      if (fscanf (geomptr, "%lf", &coorval) != 1) {
        SCOTCH_errorPrint ("main: invalid geometry file (3)");
        exit (EXIT_FAILURE);
      }
      if (geomtab[(vertnum - (long) baseval) * dimnnbr + dimnnum] != coorval) {
        SCOTCH_errorPrint ("main: coordinate %ld of vertex %ld is %g, not %g as in the file",
                           dimnnum, vertnum, geomtab[(vertnum - (long) baseval) * dimnnbr + dimnnum], coorval);
        exit (EXIT_FAILURE);
      }
    }
  }
  fclose (geomptr);

  SCOTCH_geomExit  (&geomdat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
