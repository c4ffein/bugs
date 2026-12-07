/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads a graph and its geometry in the Scotch formats, and
**  checks that the geometry holds the dimension and the coordinates of the
**  file.  It then saves the geometry, loads the saved file back and checks
**  that nothing was lost.
**
**  Usage: test_graph_geom_load_scot graph_file geometry_file saved_geometry_file
**    geometry_file : of dimension 2, where the vertex of index i is at
**                    (i, 10 + i)
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define DIMNNBR                     2

static
void
geomCheck (
const SCOTCH_Geom * const   geomptr,
const SCOTCH_Num            vertnbr,
const char * const          nameptr)
{
  SCOTCH_Num          dimnnbr;
  double *            geomtab;
  SCOTCH_Num          vertnum;

  SCOTCH_geomData (geomptr, &dimnnbr, &geomtab);
  if (dimnnbr != DIMNNBR) {
    SCOTCH_errorPrint ("main: %s geometry is of dimension %ld, not %d", nameptr, (long) dimnnbr, DIMNNBR);
    exit (EXIT_FAILURE);
  }
  if (geomtab == NULL) {
    SCOTCH_errorPrint ("main: %s geometry has no coordinates", nameptr);
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
    if ((geomtab[vertnum * DIMNNBR]     != (double) vertnum) ||
        (geomtab[vertnum * DIMNNBR + 1] != (double) (10 + vertnum))) {
      SCOTCH_errorPrint ("main: %s geometry has vertex %ld at (%g, %g), not (%ld, %ld)", nameptr, (long) vertnum,
                         geomtab[vertnum * DIMNNBR], geomtab[vertnum * DIMNNBR + 1], (long) vertnum, (long) (10 + vertnum));
      exit (EXIT_FAILURE);
    }
  }
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Geom         geomdat;
  SCOTCH_Geom         savedat;
  SCOTCH_Num          vertnbr;
  FILE *              grafptr;
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 4) {
    SCOTCH_errorPrint ("usage: %s graph_file geometry_file saved_geometry_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  if ((SCOTCH_graphInit (&grafdat) != 0) ||
      (SCOTCH_geomInit  (&geomdat) != 0) ||
      (SCOTCH_geomInit  (&savedat) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize graph and geometries");
    exit (EXIT_FAILURE);
  }

  if (((grafptr = fopen (argv[1], "r")) == NULL) ||
      ((fileptr = fopen (argv[2], "r")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open file (1)");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphGeomLoadScot (&grafdat, &geomdat, grafptr, fileptr, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph and geometry");
    exit (EXIT_FAILURE);
  }
  fclose (grafptr);
  fclose (fileptr);

  SCOTCH_graphSize (&grafdat, &vertnbr, NULL);
  geomCheck (&geomdat, vertnbr, "loaded");

  if ((fileptr = fopen (argv[3], "w")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file (2)");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphGeomSaveScot (&grafdat, &geomdat, NULL, fileptr, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot save geometry");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  if ((fileptr = fopen (argv[3], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file (3)");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphGeomLoadScot (&grafdat, &savedat, NULL, fileptr, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot load saved geometry");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  geomCheck (&savedat, vertnbr, "saved");

  SCOTCH_geomExit  (&savedat);
  SCOTCH_geomExit  (&geomdat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
