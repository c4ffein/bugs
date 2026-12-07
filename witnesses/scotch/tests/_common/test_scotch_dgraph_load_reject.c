/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads a distributed graph from a file that is not valid
**  and checks that SCOTCH_dgraphLoad() rejects it on every process,
**  after which the graph can still be freed.  The memory errors of a
**  loader that trusts what it reads are for the sanitizers to catch; a
**  process that never returns, for the time limit of the test.
**
**  Usage: test_scotch_dgraph_load_reject invalid_graph_file
**    invalid_graph_file : a centralized graph file, read by process 0,
**                         or, when its name contains "%r", the
**                         fragments of a distributed graph file, "%r"
**                         standing for the rank of each process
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
  MPI_Comm            proccomm;
  int                 procglbnbr;
  int                 proclocnum;
  SCOTCH_Dgraph       grafdat;
  FILE *              fileptr;
  const char *        rankptr;
  int                 thrdprolvl;
  int                 reduloctab[2];
  int                 reduglbtab[2];
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s invalid_graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  MPI_Comm_size (MPI_COMM_WORLD, &procglbnbr);
  MPI_Comm_rank (MPI_COMM_WORLD, &proclocnum);
  if (MPI_Comm_dup (MPI_COMM_WORLD, &proccomm) != MPI_SUCCESS) { /* What the loader leaves on its communicator must not disturb the test */
    SCOTCH_errorPrint ("main: cannot duplicate communicator");
    exit (EXIT_FAILURE);
  }

  fileptr = NULL;
  if ((rankptr = strstr (argv[1], "%r")) != NULL) { /* One fragment per process */
    char                nametab[1024];

    snprintf (nametab, sizeof (nametab), "%.*s%d%s", (int) (rankptr - argv[1]), argv[1], proclocnum, rankptr + 2);
    fileptr = fopen (nametab, "r");
  }
  else if (proclocnum == 0)                       /* One file, for process 0 */
    fileptr = fopen (argv[1], "r");
  if (((rankptr != NULL) || (proclocnum == 0)) && (fileptr == NULL)) {
    SCOTCH_errorPrint ("main: cannot open graph file");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }

  o = SCOTCH_dgraphLoad (&grafdat, fileptr, -1, 0);

  if (fileptr != NULL)
    fclose (fileptr);

  reduloctab[0] = (o != 0) ? 1 : 0;               /* Processes which rejected the file */
  reduloctab[1] = 1;
  if (MPI_Allreduce (reduloctab, reduglbtab, 2, MPI_INT, MPI_SUM, MPI_COMM_WORLD) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot communicate");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[0] != reduglbtab[1]) {
    if (proclocnum == 0)
      SCOTCH_errorPrint ("main: invalid graph file accepted by %d of %d processes", reduglbtab[1] - reduglbtab[0], reduglbtab[1]);
    MPI_Finalize ();
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphExit (&grafdat);
  MPI_Comm_free (&proccomm);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
