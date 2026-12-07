/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test folds a distributed graph onto each of the two halves of
**  the processes with dgraphFoldDup(), the two folds being performed in
**  sequence (MPI is initialized without thread support and the context
**  has one thread), while the preloaded allocation shim (allocshim.c)
**  makes an allocation of the first fold fail on one process.
**
**  dgraphFoldDup() must return on every process, with an error on the
**  process that failed: a process which waits forever for the messages
**  of a fold that its peer did not perform makes the test time out.
*/

#include <mpi.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/dgraph.h"

#include "ptscotch.h"

extern long                 fi_failed           (void) __attribute__ ((weak));

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 proclocnum;
  SCOTCH_Dgraph       orggrafdat;
  Dgraph              fldgrafdat;
  Context             contdat;
  FILE *              fileptr;
  int                 reduloctab[2];
  int                 reduglbtab[2];
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {   /* No thread support: folds cannot be concurrent */
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }
  if (fi_failed == NULL) {                        /* No allocation can fail without the shim */
    MPI_Finalize ();
    exit (77);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_rank (proccomm, &proclocnum);

  contextInit (&contdat);
  if ((contextThreadInit2 (&contdat, 1, NULL) != 0) || /* One thread per process */
      (contextCommit      (&contdat)          != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_dgraphInit (&orggrafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  fileptr = NULL;
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[1], "r")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open graph file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphLoad (&orggrafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  if (fileptr != NULL)
    fclose (fileptr);

  o = dgraphFoldDup ((Dgraph *) &orggrafdat, &fldgrafdat, NULL, NULL, MPI_INT, &contdat);

  reduloctab[0] = (fi_failed () != 0) ? 1 : 0;    /* Processes meet again, if all of them returned */
  reduloctab[1] = ((fi_failed () != 0) && (o == 0)) ? 1 : 0;
  if (MPI_Allreduce (reduloctab, reduglbtab, 2, MPI_INT, MPI_MAX, proccomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[0] == 0) {                       /* Allocation to fail no longer exists: nothing was tested */
    SCOTCH_errorPrint ("main: no allocation failed");
    MPI_Finalize ();
    exit (77);
  }
  if (reduglbtab[1] != 0) {
    SCOTCH_errorPrint ("main: dgraphFoldDup succeeded on a process that could not allocate memory");
    exit (EXIT_FAILURE);
  }

  if (o == 0)
    dgraphExit (&fldgrafdat);
  SCOTCH_dgraphExit (&orggrafdat);
  contextExit (&contdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
