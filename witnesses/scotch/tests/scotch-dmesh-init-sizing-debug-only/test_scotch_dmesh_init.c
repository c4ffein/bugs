/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test initializes a distributed mesh with SCOTCH_dmeshInit().
**
**  The routine stores in the opaque SCOTCH_Dmesh of the caller the Dmesh
**  structure of the library.  When the library was built so that its
**  SCOTCH_Dmesh, of size SCOTCH_dmeshSizeof(), is at least as large as
**  its Dmesh, the initialization must succeed.  When it was not (the
**  sizes computed by dummysizes do not match the sources), the routine
**  must refuse to write a Dmesh into the smaller object, as
**  SCOTCH_meshInit() and SCOTCH_graphInit() do for their structures.
**
**  The mesh is given room for both structures, so that a library that
**  does not check writes into memory that belongs to the test.
*/

#ifndef SCOTCH_PTSCOTCH
#define SCOTCH_PTSCOTCH
#endif /* SCOTCH_PTSCOTCH */

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/dmesh.h"

#include "ptscotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Dmesh *      meshptr;
  int                 sizeval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize MPI");
    exit (EXIT_FAILURE);
  }

  sizeval = SCOTCH_dmeshSizeof ();                /* Size of SCOTCH_Dmesh for the library */
  if ((meshptr = (SCOTCH_Dmesh *) malloc (sizeof (SCOTCH_Dmesh) + sizeof (Dmesh))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  o = SCOTCH_dmeshInit (meshptr, MPI_COMM_WORLD);

  if ((size_t) sizeval >= sizeof (Dmesh)) {       /* If library is consistent */
    if (o != 0) {
      SCOTCH_errorPrint ("main: cannot initialize mesh");
      exit (EXIT_FAILURE);
    }
    SCOTCH_dmeshExit (meshptr);
  }
  else if (o == 0) {
    SCOTCH_errorPrint ("main: SCOTCH_dmeshInit wrote the %d bytes of a Dmesh into a SCOTCH_Dmesh of %d bytes",
                       (int) sizeof (Dmesh), sizeval);
    exit (EXIT_FAILURE);
  }

  free (meshptr);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
