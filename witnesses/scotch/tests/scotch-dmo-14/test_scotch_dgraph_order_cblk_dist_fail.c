/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test orders a distributed graph, then asks for the number of
**  distributed column blocks of the ordering with
**  SCOTCH_dgraphOrderCblkDist (), twice: once as it is, and once while
**  the collective communication of the routine reports an error.
**
**  The routine returns a number of column blocks, with which its caller
**  sizes the arrays of SCOTCH_dgraphOrderTreeDist (), or a negative
**  value on error. When its communication fails, it must therefore
**  return a negative value on all processes.
**
**  MPI_Allreduce (), the only communication routine that
**  SCOTCH_dgraphOrderCblkDist () calls, is wrapped by means of the MPI
**  profiling interface: when the flag is set, the reduction takes place,
**  so that all processes stay in step, and an error is returned.
**
**  Usage: mpirun -np 3 test_scotch_dgraph_order_cblk_dist_fail graph_file
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

#include "ptscotch.h"

static int                  failflag = 0;         /* Flag set when MPI_Allreduce () must report an error */
static int                  failnbr  = 0;         /* Number of errors reported                            */

int
MPI_Allreduce (
const void *        sendptr,
void *              recvptr,
int                 count,
MPI_Datatype        type,
MPI_Op              op,
MPI_Comm            comm)
{
  int                 o;

  o = PMPI_Allreduce (sendptr, recvptr, count, type, op, comm);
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
  int                 procglbnbr;
  int                 proclocnum;
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Dordering    ordedat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          cblkglbnbr;                 /* Number of distributed column blocks       */
  SCOTCH_Num          cblkglbval;                 /* Value returned when communication fails   */
  FILE *              fileptr;
  int                 reduloctab[3];
  int                 reduglbtab[3];

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (MPI_Comm_dup (MPI_COMM_WORLD, &proccomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot duplicate communicator");
    exit (EXIT_FAILURE);
  }
  MPI_Comm_size (proccomm, &procglbnbr);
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

  SCOTCH_stratInit (&stradat);
  if (SCOTCH_dgraphOrderInit (&grafdat, &ordedat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize ordering");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphOrderCompute (&grafdat, &ordedat, &stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot compute ordering");
    exit (EXIT_FAILURE);
  }

  cblkglbnbr = SCOTCH_dgraphOrderCblkDist (&grafdat, &ordedat); /* The number of column blocks: at least one */
  if (cblkglbnbr < 1) {
    SCOTCH_errorPrint ("main: invalid number of distributed column blocks (%ld)", (long) cblkglbnbr);
    exit (EXIT_FAILURE);
  }

  failflag = 1;                                   /* The same call, its communication failing */
  cblkglbval = SCOTCH_dgraphOrderCblkDist (&grafdat, &ordedat);
  failflag = 0;

  reduloctab[0] = failnbr;                        /* Processes meet again */
  reduloctab[1] = (cblkglbval >= 0) ? 1 : 0;
  reduloctab[2] = (int) cblkglbval;
  if (MPI_Allreduce (reduloctab, reduglbtab, 3, MPI_INT, MPI_MAX, MPI_COMM_WORLD) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[0] == 0) {                       /* Routine made no reduction: nothing was tested */
    SCOTCH_errorPrint ("main: SCOTCH_dgraphOrderCblkDist () did not call MPI_Allreduce ()");
    MPI_Finalize ();
    exit (77);
  }
  if (reduglbtab[1] != 0) {
    if (proclocnum == 0)
      SCOTCH_errorPrint ("main: SCOTCH_dgraphOrderCblkDist () returned %d, a number of column blocks, when its communication failed (the ordering has %ld)",
                         reduglbtab[2], (long) cblkglbnbr);
    MPI_Finalize ();
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphOrderExit (&grafdat, &ordedat);
  SCOTCH_stratExit       (&stradat);
  SCOTCH_dgraphExit      (&grafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
