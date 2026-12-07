/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads a mesh file that is not valid and checks that
**  SCOTCH_meshLoad() rejects it.  The memory errors of a faulty error
**  path are for the sanitizers, or for the C library, to catch.
**
**  SCOTCH_meshLoad() frees what it allocated before it returns an
**  error: the mesh that could not be loaded is not given to
**  SCOTCH_meshExit().
**
**  usage: test_mesh_load_reject invalid_mesh_file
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
  FILE *              fileptr;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s invalid_mesh_file", argv[0]);
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_meshInit (&meshdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mesh");
    exit (EXIT_FAILURE);
  }
  o = SCOTCH_meshLoad (&meshdat, fileptr, -1);
  fclose (fileptr);

  if (o == 0) {
    SCOTCH_errorPrint ("main: invalid mesh accepted");
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
