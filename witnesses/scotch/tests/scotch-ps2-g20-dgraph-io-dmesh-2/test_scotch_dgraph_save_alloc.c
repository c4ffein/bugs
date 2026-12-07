/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test makes every memory allocation that SCOTCH_dgraphSave()
**  itself performs on one process fail in turn, and checks that the
**  routine then returns an error on every process.  When no allocation
**  fails, it checks that the graph that was saved can be loaded back.
**
**  The graph must have vertex labels: SCOTCH_dgraphSave() then needs
**  an array for the labels of the ghost vertices.  The allocations of
**  the routines it calls are not those of this test: run it with
**  FI_FROM=dgraphSave.
**
**  Usage: test_scotch_dgraph_save_alloc labeled_graph_file failing_process
**  Each process writes "saved_<rank>.dgr" in the current directory.
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>

#include "ptscotch.h"
#include "../_common/fishim.h"

int
main (
int                 argc,
char *              argv[])
{
  int                 procglbnbr;
  int                 proclocnum;
  int                 procfalnum;                 /* Process the allocations of which fail */
  MPI_Comm            proccomm;
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Dgraph       savedat;
  char                nametab[64];
  FILE *              fileptr;
  int                 thrdprolvl;
  long                failnum;
  int                 reduloctab[2];
  int                 reduglbtab[2];
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s labeled_graph_file failing_process", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (fiLoaded () == 0) {
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    MPI_Finalize ();
    exit (77);
  }

  MPI_Comm_size (MPI_COMM_WORLD, &procglbnbr);
  MPI_Comm_rank (MPI_COMM_WORLD, &proclocnum);
  procfalnum = atoi (argv[2]);
  if ((procfalnum < 0) || (procfalnum >= procglbnbr)) {
    SCOTCH_errorPrint ("main: invalid failing process number");
    exit (EXIT_FAILURE);
  }

  if (MPI_Comm_dup (MPI_COMM_WORLD, &proccomm) != MPI_SUCCESS) { /* The test agrees on results on a communicator of its own */
    SCOTCH_errorPrint ("main: cannot duplicate communicator");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph (1)");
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

  if (SCOTCH_dgraphGhst (&grafdat) != 0) {        /* The ghost edge array is not what is tested */
    SCOTCH_errorPrint ("main: cannot compute ghost edge array");
    exit (EXIT_FAILURE);
  }

  snprintf (nametab, sizeof (nametab), "saved_%d.dgr", proclocnum);

  for (failnum = 0; ; failnum ++) {
    if ((fileptr = fopen (nametab, "w")) == NULL) {
      SCOTCH_errorPrint ("main: cannot open output file");
      exit (EXIT_FAILURE);
    }

    if (proclocnum == procfalnum)
      fiArm (failnum);
    o = SCOTCH_dgraphSave (&grafdat, fileptr);
    reduloctab[0] = (proclocnum == procfalnum) ? fiDisarm () : 0; /* Whether an allocation failed       */
    reduloctab[1] = (o != 0) ? 1 : 0;             /* Number of processes on which the save failed */

    fclose (fileptr);

    if (MPI_Allreduce (reduloctab, reduglbtab, 2, MPI_INT, MPI_SUM, MPI_COMM_WORLD) != MPI_SUCCESS) {
      SCOTCH_errorPrint ("main: cannot communicate (1)");
      exit (EXIT_FAILURE);
    }
    if (reduglbtab[0] == 0)                       /* No allocation left to fail */
      break;
    if (reduglbtab[1] != procglbnbr) {
      if (proclocnum == 0)
        SCOTCH_errorPrint ("main: failure of allocation %ld on process %d reported on %d of %d processes",
                           failnum, procfalnum, reduglbtab[1], procglbnbr);
      MPI_Finalize ();
      exit (EXIT_FAILURE);
    }
  }

  if (failnum < 1) {                              /* The ghost label array, at least */
    SCOTCH_errorPrint ("main: no allocation was made to fail");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[1] != 0) {
    if (proclocnum == 0)
      SCOTCH_errorPrint ("main: cannot save graph");
    MPI_Finalize ();
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_dgraphInit (&savedat, proccomm) != 0) { /* What was saved is the graph */
    SCOTCH_errorPrint ("main: cannot initialize graph (2)");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (nametab, "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open saved file");
    exit (EXIT_FAILURE);
  }
  o = SCOTCH_dgraphLoad (&savedat, fileptr, -1, 0);
  fclose (fileptr);
  if (o == 0)
    o = SCOTCH_dgraphCheck (&savedat);
  reduloctab[0] = (o != 0) ? 1 : 0;
  if (MPI_Allreduce (reduloctab, reduglbtab, 1, MPI_INT, MPI_SUM, MPI_COMM_WORLD) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot communicate (2)");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[0] != 0) {
    if (proclocnum == 0)
      SCOTCH_errorPrint ("main: cannot load saved graph back");
    MPI_Finalize ();
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphExit (&savedat);
  SCOTCH_dgraphExit (&grafdat);
  MPI_Comm_free (&proccomm);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
