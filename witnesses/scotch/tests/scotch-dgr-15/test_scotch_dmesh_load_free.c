/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads a distributed mesh with SCOTCH_dmeshLoad() and
**  frees it with SCOTCH_dmeshExit().  Run with LeakSanitizer, it
**  checks that nothing of the mesh remains allocated.  The mesh
**  structure is itself allocated and freed, so that nothing in the
**  program still points to what it owned.
**
**  Usage: test_scotch_dmesh_load_free mesh_file
**    mesh_file : the fragment of each process, "%r" in its name
**                standing for the rank of the process
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ptscotch.h"

int
main (
int                 argc,
char *              argv[])
{
  int                 proclocnum;
  SCOTCH_Dmesh *      meshptr;
  SCOTCH_Num          velmglbnbr;
  SCOTCH_Num          velmlocnbr;
  FILE *              fileptr;
  const char *        rankptr;
  char                nametab[1024];
  int                 thrdprolvl;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s mesh_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  MPI_Comm_rank (MPI_COMM_WORLD, &proclocnum);

  if ((rankptr = strstr (argv[1], "%r")) != NULL)
    snprintf (nametab, sizeof (nametab), "%.*s%d%s", (int) (rankptr - argv[1]), argv[1], proclocnum, rankptr + 2);
  else
    snprintf (nametab, sizeof (nametab), "%s", argv[1]);
  if ((fileptr = fopen (nametab, "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open mesh file");
    exit (EXIT_FAILURE);
  }

  if (((meshptr = SCOTCH_dmeshAlloc ()) == NULL) ||
      (SCOTCH_dmeshInit (meshptr, MPI_COMM_WORLD) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize mesh");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dmeshLoad (meshptr, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load mesh");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  SCOTCH_dmeshSize (meshptr, &velmglbnbr, &velmlocnbr, NULL, NULL, NULL);
  if ((velmglbnbr < 1) || (velmlocnbr < 0) || (velmlocnbr > velmglbnbr)) {
    SCOTCH_errorPrint ("main: invalid mesh");
    exit (EXIT_FAILURE);
  }

  SCOTCH_dmeshExit (meshptr);
  SCOTCH_memFree   (meshptr);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
