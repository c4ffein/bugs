/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test computes the ghost edge array of a distributed graph with
**  SCOTCH_dgraphGhst() while the agreement that ends the computation
**  reports that some process could not allocate its arrays.  The routine
**  must fail on every process, and SCOTCH_dgraphExit() must then leave
**  no memory allocated.
**
**  The failure is simulated on the healthy side: MPI_Allreduce() is
**  wrapped, by means of the MPI profiling interface, so as to set the
**  error flag that dgraphGhst2() reads in the first cell of the reduced
**  array.  The blocks are counted by the preloaded allocation shim
**  (allocshim.c).
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

#include "ptscotch.h"

extern void                 fi_track            (int) __attribute__ ((weak));
extern long                 fi_live             (void) __attribute__ ((weak));

static int                  failflag = 0;         /* Flag set when reductions must report an error */

int
MPI_Allreduce (
const void *        sendptr,
void *              recvptr,
int                 count,
MPI_Datatype        datatype,
MPI_Op              op,
MPI_Comm            comm)
{
  int                 typesiz;
  int                 o;

  o = PMPI_Allreduce (sendptr, recvptr, count, datatype, op, comm);
  if ((failflag != 0) &&
      (MPI_Type_size (datatype, &typesiz) == MPI_SUCCESS) &&
      ((size_t) count * (size_t) typesiz >= sizeof (SCOTCH_Num)))
    *((SCOTCH_Num *) recvptr) = 1;                /* As if another process had set the error flag */

  return (o);
}

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 proclocnum;
  SCOTCH_Dgraph       grafdat;
  FILE *              fileptr;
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

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }
  if ((fi_track == NULL) || (fi_live == NULL)) {  /* Nothing can be counted without the shim */
    MPI_Finalize ();
    exit (77);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_rank (proccomm, &proclocnum);

  fileptr = NULL;
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[1], "r")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open graph file");
    exit (EXIT_FAILURE);
  }

  fi_track (1);                                   /* Record the blocks allocated by the library from now on */

  if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphLoad (&grafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  if (fileptr != NULL)
    fclose (fileptr);

  failflag = 1;
  o = SCOTCH_dgraphGhst (&grafdat);
  failflag = 0;

  SCOTCH_dgraphExit (&grafdat);

  fi_track (0);
  bloknbr = fi_live ();

  if (o == 0) {
    SCOTCH_errorPrint ("main: ghost edge array computed although a process failed");
    exit (EXIT_FAILURE);
  }
  if (bloknbr != 0) {
    SCOTCH_errorPrint ("main: %ld memory blocks still allocated after the failed SCOTCH_dgraphGhst and SCOTCH_dgraphExit", bloknbr);
    exit (EXIT_FAILURE);
  }

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
