/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test asks SCOTCH_dgraphBuildGrid3D() for a grid that cannot
**  exist: a dimension or an increment that is not strictly positive.
**  The routine must return an error, on every process.
**
**  usage: test_scotch_dgraph_build_grid3d_reject dimx dimy dimz incr
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

#include "ptscotch.h"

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
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Num          dimxval;
  SCOTCH_Num          dimyval;
  SCOTCH_Num          dimzval;
  SCOTCH_Num          incrval;
#ifdef SCOTCH_PTHREAD
  int                 thrdprolvl;
#endif /* SCOTCH_PTHREAD */

  SCOTCH_errorProg (argv[0]);

#ifdef SCOTCH_PTHREAD
  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize (1)");
    exit (EXIT_FAILURE);
  }
#else /* SCOTCH_PTHREAD */
  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize (2)");
    exit (EXIT_FAILURE);
  }
#endif /* SCOTCH_PTHREAD */

  if (argc != 5) {
    SCOTCH_errorPrint ("usage: %s dimx dimy dimz incr", argv[0]);
    exit (EXIT_FAILURE);
  }
  dimxval = (SCOTCH_Num) atol (argv[1]);
  dimyval = (SCOTCH_Num) atol (argv[2]);
  dimzval = (SCOTCH_Num) atol (argv[3]);
  incrval = (SCOTCH_Num) atol (argv[4]);

  if (SCOTCH_dgraphInit (&grafdat, MPI_COMM_WORLD) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_dgraphBuildGrid3D (&grafdat, 0, dimxval, dimyval, dimzval, incrval, 0) == 0) {
    SCOTCH_errorPrint ("main: SCOTCH_dgraphBuildGrid3D() accepts a grid of %ld x %ld x %ld vertices with an increment of %ld",
                       (long) dimxval, (long) dimyval, (long) dimzval, (long) incrval);
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphExit (&grafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
