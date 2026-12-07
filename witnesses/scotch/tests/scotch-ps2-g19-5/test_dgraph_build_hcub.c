/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls dgraphBuildHcub() with a hypercube dimension that is
**  not the same on all the processes.  The routine must report the error
**  on every process and leave no memory allocated.  The blocks are
**  counted by the preloaded allocation shim (allocshim.c).
*/

#include <mpi.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/dgraph.h"

#include "ptscotch.h"

extern void                 fi_track            (int) __attribute__ ((weak));
extern long                 fi_live             (void) __attribute__ ((weak));

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 proclocnum;
  SCOTCH_Dgraph       grafdat;
  Gnum                hcubdim;
  long                bloknbr;
  int                 o;
#ifdef SCOTCH_PTHREAD
  int                 thrdprolvl;
#endif /* SCOTCH_PTHREAD */

  SCOTCH_errorProg (argv[0]);

#ifdef SCOTCH_PTHREAD
  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
#else /* SCOTCH_PTHREAD */
  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {
#endif /* SCOTCH_PTHREAD */
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if ((fi_track == NULL) || (fi_live == NULL)) {  /* Nothing can be counted without the shim */
    MPI_Finalize ();
    exit (77);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_rank (proccomm, &proclocnum);

  hcubdim = (proclocnum == 0) ? 3 : 4;            /* First process disagrees with the others */

  if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }

  fi_track (1);
  o = dgraphBuildHcub ((Dgraph *) &grafdat, hcubdim, 0, 0);
  fi_track (0);
  bloknbr = fi_live ();

  if (o == 0) {
    SCOTCH_errorPrint ("main: inconsistent parameters accepted");
    exit (EXIT_FAILURE);
  }
  if (bloknbr != 0) {
    SCOTCH_errorPrint ("main: dgraphBuildHcub left %ld memory blocks allocated after its failure", bloknbr);
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphExit (&grafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
