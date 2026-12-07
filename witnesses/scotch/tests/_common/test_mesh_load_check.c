/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads a valid mesh file with SCOTCH_meshLoad() and the
**  given base value (-1 to keep the one of the file), and checks that
**  the mesh has the wanted base, that it is consistent, and that it can
**  be freed.
**
**  usage: test_mesh_load_check mesh_file base
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Mesh         meshdat;
  SCOTCH_Num          baseval;
  SCOTCH_Num          velmbas;
  SCOTCH_Num          vnodbas;
  SCOTCH_Num          velmnbr;
  SCOTCH_Num          vnodnbr;
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s mesh_file base", argv[0]);
    exit (EXIT_FAILURE);
  }
  baseval = (SCOTCH_Num) atol (argv[2]);

  if (SCOTCH_meshInit (&meshdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mesh");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshLoad (&meshdat, fileptr, baseval) != 0) {
    SCOTCH_errorPrint ("main: cannot load mesh");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  SCOTCH_meshData (&meshdat, &velmbas, &vnodbas, &velmnbr, &vnodnbr, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
  if ((velmnbr <= 0) || (vnodnbr <= 0)) {
    SCOTCH_errorPrint ("main: empty mesh");
    exit (EXIT_FAILURE);
  }
  if ((baseval != -1) &&
      (((velmbas < vnodbas) ? velmbas : vnodbas) != baseval)) {
    SCOTCH_errorPrint ("main: mesh loaded with base %ld has its elements from %ld and its nodes from %ld",
                       (long) baseval, (long) velmbas, (long) vnodbas);
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshCheck (&meshdat) != 0) {
    SCOTCH_errorPrint ("main: mesh loaded with base %ld is not consistent", (long) baseval);
    exit (EXIT_FAILURE);
  }

  SCOTCH_meshExit (&meshdat);

  exit (EXIT_SUCCESS);
}
