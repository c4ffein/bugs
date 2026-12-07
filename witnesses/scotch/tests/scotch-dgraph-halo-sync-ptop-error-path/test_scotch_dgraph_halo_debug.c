/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test spreads vertex data to the ghost vertices of a distributed
**  graph with SCOTCH_dgraphHalo() while the consistency check that
**  dgraphHaloSync2() performs when compiled with SCOTCH_DEBUG_DGRAPH2
**  fails: MPI_Alltoall(), which only dgraphHaloCheck() uses, is wrapped
**  by means of the MPI profiling interface so as to report an error.
**  The exchange must fail on every process and leave no memory
**  allocated.  The blocks are counted by the preloaded allocation shim
**  (allocshim.c).
**
**  It must be linked with a dgraph_halo.c compiled with
**  SCOTCH_DEBUG_DGRAPH2 (see check.sh).
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

#include "ptscotch.h"

extern void                 fi_track            (int) __attribute__ ((weak));
extern long                 fi_live             (void) __attribute__ ((weak));

static int                  failflag = 0;         /* Flag set when MPI_Alltoall() must report an error */
static int                  failnbr  = 0;         /* Number of errors reported                          */

int
MPI_Alltoall (
const void *        sendptr,
int                 sendnbr,
MPI_Datatype        sendtype,
void *              recvptr,
int                 recvnbr,
MPI_Datatype        recvtype,
MPI_Comm            comm)
{
  int                 o;

  o = PMPI_Alltoall (sendptr, sendnbr, sendtype, recvptr, recvnbr, recvtype, comm);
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
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Num          vertgstnbr;
  SCOTCH_Num *        datatab;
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

  if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  fileptr = NULL;
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[1], "r")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open graph file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphLoad (&grafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  if (fileptr != NULL)
    fclose (fileptr);

  if (SCOTCH_dgraphGhst (&grafdat) != 0) {        /* Ghost data are not part of what is counted */
    SCOTCH_errorPrint ("main: cannot compute ghost edge array");
    exit (EXIT_FAILURE);
  }
  SCOTCH_dgraphData (&grafdat, NULL, NULL, NULL, NULL, &vertgstnbr, NULL, NULL, NULL, NULL,
                     NULL, NULL, NULL, NULL, NULL, NULL, NULL);
  if ((datatab = malloc ((vertgstnbr + 1) * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (o = 0; o < vertgstnbr; o ++)
    datatab[o] = proclocnum;

  fi_track (1);
  failflag = 1;
  o = SCOTCH_dgraphHalo (&grafdat, datatab, SCOTCH_NUM_MPI);
  failflag = 0;
  fi_track (0);
  bloknbr = fi_live ();

  if (failnbr == 0) {                             /* If the debug check was not run */
    SCOTCH_errorPrint ("main: dgraphHaloSync() not compiled with SCOTCH_DEBUG_DGRAPH2");
    exit (EXIT_FAILURE);
  }
  if (o == 0) {
    SCOTCH_errorPrint ("main: halo exchange succeeded although its check failed");
    exit (EXIT_FAILURE);
  }
  if (bloknbr != 0) {
    SCOTCH_errorPrint ("main: SCOTCH_dgraphHalo left %ld memory blocks allocated after its failure", bloknbr);
    exit (EXIT_FAILURE);
  }

  free (datatab);
  SCOTCH_dgraphExit (&grafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
