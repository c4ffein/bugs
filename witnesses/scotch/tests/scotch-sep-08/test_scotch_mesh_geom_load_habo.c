/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads the first matrix of a Harwell-Boeing elemental file
**  as a mesh, with SCOTCH_meshGeomLoadHabo(). A valid file must yield a
**  mesh that SCOTCH_meshCheck() finds consistent, with the numbers of
**  elements and of nodes that the file announces. A file that is not
**  valid must be rejected.
**
**  usage: test_scotch_mesh_geom_load_habo check file velmnbr vnodnbr
**         test_scotch_mesh_geom_load_habo reject file
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Mesh         meshdat;
  SCOTCH_Geom         geomdat;
  SCOTCH_Num          velmnbr;
  SCOTCH_Num          vnodnbr;
  FILE *              fileptr;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (((argc != 5) || (strcmp (argv[1], "check")  != 0)) &&
      ((argc != 3) || (strcmp (argv[1], "reject") != 0))) {
    SCOTCH_errorPrint ("usage: %s check file velmnbr vnodnbr | reject file", argv[0]);
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[2], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }

  if ((SCOTCH_meshInit (&meshdat) != 0) ||
      (SCOTCH_geomInit (&geomdat) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize structures");
    exit (EXIT_FAILURE);
  }
  o = SCOTCH_meshGeomLoadHabo (&meshdat, &geomdat, fileptr, NULL, "0");
  fclose (fileptr);

  if (argc == 3) {                                /* The file is not valid */
    if (o == 0) {
      SCOTCH_errorPrint ("main: invalid mesh accepted");
      exit (EXIT_FAILURE);
    }
    exit (EXIT_SUCCESS);                          /* The loader frees what it allocated when it fails */
  }

  if (o != 0) {
    SCOTCH_errorPrint ("main: cannot load mesh");
    exit (EXIT_FAILURE);
  }
  SCOTCH_meshSize (&meshdat, &velmnbr, &vnodnbr, NULL);
  if ((velmnbr != (SCOTCH_Num) atol (argv[3])) ||
      (vnodnbr != (SCOTCH_Num) atol (argv[4]))) {
    SCOTCH_errorPrint ("main: loaded mesh has %ld elements and %ld nodes, not %s and %s",
                       (long) velmnbr, (long) vnodnbr, argv[3], argv[4]);
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshCheck (&meshdat) != 0) {
    SCOTCH_errorPrint ("main: loaded mesh is not consistent");
    exit (EXIT_FAILURE);
  }

  SCOTCH_geomExit (&geomdat);
  SCOTCH_meshExit (&meshdat);

  exit (EXIT_SUCCESS);
}
