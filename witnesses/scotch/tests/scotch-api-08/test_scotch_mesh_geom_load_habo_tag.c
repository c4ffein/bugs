/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads the first matrix of a Harwell-Boeing elemental file
**  as a mesh with SCOTCH_meshGeomLoadHabo() and the string "0", then
**  loads it again without naming a rank: through the Fortran interface
**  of the routine, called as a Fortran compiler calls it, or with a
**  null string, which SCOTCH_graphGeomLoadHabo() takes for the first
**  matrix. Both must load the same mesh.
**
**  usage: test_scotch_mesh_geom_load_habo_tag fortran|null file
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

/* The Fortran interface of SCOTCH_meshGeomLoadHabo(): every argument
** by reference, and the length of the character string by value after
** the last of them.
*/

void                        SCOTCHFMESHGEOMLOADHABO (SCOTCH_Mesh * const, SCOTCH_Geom * const, const int * const, const int * const, const char * const, int * const, const int);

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
  SCOTCH_Mesh         rmshdat;                    /* Reference mesh, loaded with "0" */
  SCOTCH_Geom         geomdat;
  SCOTCH_Num          sizetab[3];
  SCOTCH_Num          rsiztab[3];
  FILE *              fileptr1;
  FILE *              fileptr2;
  int                 filenum1;
  int                 filenum2;
  int                 fortflag;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 3) || ((strcmp (argv[1], "fortran") != 0) && (strcmp (argv[1], "null") != 0))) {
    SCOTCH_errorPrint ("usage: %s fortran|null file", argv[0]);
    exit (EXIT_FAILURE);
  }
  fortflag = (strcmp (argv[1], "fortran") == 0);

  if ((SCOTCH_meshInit (&meshdat) != 0) ||
      (SCOTCH_meshInit (&rmshdat) != 0) ||
      (SCOTCH_geomInit (&geomdat) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize structures");
    exit (EXIT_FAILURE);
  }

  if ((fileptr1 = fopen (argv[2], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file (1)");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshGeomLoadHabo (&rmshdat, &geomdat, fileptr1, NULL, "0") != 0) {
    SCOTCH_errorPrint ("main: cannot load reference mesh");
    exit (EXIT_FAILURE);
  }
  SCOTCH_meshSize (&rmshdat, &rsiztab[0], &rsiztab[1], &rsiztab[2]);
  if ((rsiztab[0] <= 0) || (rsiztab[1] <= 0) || (rsiztab[2] <= 0)) {
    SCOTCH_errorPrint ("main: reference mesh is empty");
    exit (EXIT_FAILURE);
  }

  rewind (fileptr1);
  if ((fileptr2 = fopen (argv[2], "r")) == NULL) { /* The Fortran interface wants two valid handles */
    SCOTCH_errorPrint ("main: cannot open file (2)");
    exit (EXIT_FAILURE);
  }
  if (fortflag != 0) {
    filenum1 = fileno (fileptr1);
    filenum2 = fileno (fileptr2);
    o = -1;
    SCOTCHFMESHGEOMLOADHABO (&meshdat, &geomdat, &filenum1, &filenum2, "0", &o, 1);
  }
  else
    o = SCOTCH_meshGeomLoadHabo (&meshdat, &geomdat, fileptr1, fileptr2, NULL);
  fclose (fileptr2);
  fclose (fileptr1);

  if (o != 0) {
    SCOTCH_errorPrint ("main: cannot load mesh (%d)", o);
    exit (EXIT_FAILURE);
  }
  SCOTCH_meshSize (&meshdat, &sizetab[0], &sizetab[1], &sizetab[2]);
  if (memcmp (sizetab, rsiztab, sizeof (sizetab)) != 0) {
    SCOTCH_errorPrint ("main: loaded a mesh of %ld elements, %ld nodes and %ld arcs, not %ld, %ld and %ld",
                       (long) sizetab[0], (long) sizetab[1], (long) sizetab[2],
                       (long) rsiztab[0], (long) rsiztab[1], (long) rsiztab[2]);
    exit (EXIT_FAILURE);
  }

  SCOTCH_geomExit (&geomdat);
  SCOTCH_meshExit (&rmshdat);
  SCOTCH_meshExit (&meshdat);

  exit (EXIT_SUCCESS);
}
