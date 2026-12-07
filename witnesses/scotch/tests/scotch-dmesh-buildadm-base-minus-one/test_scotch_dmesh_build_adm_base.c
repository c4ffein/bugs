/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test gives SCOTCH_dmeshBuildAdm() a small distributed mesh,
**  two triangles that share an edge, on four nodes, all on the first
**  process, numbered from the given base value.
**
**  The base value of a mesh that the user builds is 0 or 1: with one
**  of them the routine must succeed; with any other value it must
**  return an error. In particular -1, by which the routines that load
**  a mesh are told to keep the base value of the file, means nothing
**  for arrays that the user provides.
**
**  Usage: test_scotch_dmesh_build_adm_base base
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

#include "ptscotch.h"

#define VELMNBR                     2
#define EELMNBR                     6
#define VNODNBR                     4

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Dmesh        meshdat;
  SCOTCH_Num          velmloctab[VELMNBR + 1] = { 0, 3, 6 };
  SCOTCH_Num          eelmloctab[EELMNBR]     = { 0, 1, 2, 1, 2, 3 };
  SCOTCH_Num          baseval;
  int                 proclocnum;
  int                 thrdprolvl;
  int                 i;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize MPI");
    exit (EXIT_FAILURE);
  }
  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s base", argv[0]);
    exit (EXIT_FAILURE);
  }
  baseval = (SCOTCH_Num) atol (argv[1]);

  MPI_Comm_rank (MPI_COMM_WORLD, &proclocnum);

  for (i = 0; i <= VELMNBR; i ++)                 /* Number the mesh from the base value */
    velmloctab[i] += baseval;
  for (i = 0; i < EELMNBR; i ++)
    eelmloctab[i] += baseval;

  if (SCOTCH_dmeshInit (&meshdat, MPI_COMM_WORLD) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mesh");
    exit (EXIT_FAILURE);
  }
  o = SCOTCH_dmeshBuildAdm (&meshdat, baseval,
                            (proclocnum == 0) ? VELMNBR : 0, velmloctab + ((proclocnum == 0) ? 0 : VELMNBR),
                            (proclocnum == 0) ? EELMNBR : 0, eelmloctab, VNODNBR);

  if ((baseval == 0) || (baseval == 1)) {
    if (o != 0) {
      SCOTCH_errorPrint ("main: cannot build mesh of base value %ld", (long) baseval);
      exit (EXIT_FAILURE);
    }
  }
  else if (o == 0) {
    SCOTCH_errorPrint ("main: mesh of base value %ld accepted", (long) baseval);
    exit (EXIT_FAILURE);
  }

  SCOTCH_dmeshExit (&meshdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
