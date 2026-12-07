/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test folds a distributed graph with dgraphFold() while the
**  consistency checks that dgraphFoldComm() performs when compiled with
**  SCOTCH_DEBUG_DGRAPH2 fail: MPI_Allgather() is wrapped, by means of
**  the MPI profiling interface, so as to report an error.  The fold must
**  return an error on every process.  The memory errors of a faulty
**  error path (double free) are for the sanitizers, or for the C
**  library, to catch.
**
**  It must be linked with a dgraph_fold_comm.c compiled with
**  SCOTCH_DEBUG_DGRAPH2 (see check.sh).
*/

#include <mpi.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/dgraph.h"

#include "ptscotch.h"

static int                  failflag = 0;         /* Flag set when MPI_Allgather() must report an error */
static int                  failnbr  = 0;         /* Number of errors reported                           */

int
MPI_Allgather (
const void *        sendptr,
int                 sendnbr,
MPI_Datatype        sendtype,
void *              recvptr,
int                 recvnbr,
MPI_Datatype        recvtype,
MPI_Comm            comm)
{
  int                 o;

  o = PMPI_Allgather (sendptr, sendnbr, sendtype, recvptr, recvnbr, recvtype, comm);
  if (failflag != 0) {
    failnbr ++;
    o = MPI_ERR_OTHER;
  }

  return (o);
}

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 proclocnum;
  SCOTCH_Dgraph       orggrafdat;
  Dgraph              fldgrafdat;
  FILE *              fileptr;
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

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_rank (proccomm, &proclocnum);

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

  failflag = 1;
  o = dgraphFold ((Dgraph *) &orggrafdat, 0, &fldgrafdat, NULL, NULL, MPI_INT);
  failflag = 0;

  if (failnbr == 0) {                             /* If the debug checks were not run */
    SCOTCH_errorPrint ("main: dgraphFoldComm() not compiled with SCOTCH_DEBUG_DGRAPH2");
    exit (EXIT_FAILURE);
  }
  if (o == 0) {
    SCOTCH_errorPrint ("main: fold succeeded although its checks failed");
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphExit (&orggrafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
