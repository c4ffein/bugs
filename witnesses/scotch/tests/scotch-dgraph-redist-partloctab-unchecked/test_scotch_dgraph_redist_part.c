/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test redistributes a distributed graph with SCOTCH_dgraphRedist()
**  and a part array that keeps every vertex on its process, but for the
**  first vertex of the first process, which is given the part number of
**  the command line.
**
**  When this number is the rank of a process, the graph must be
**  redistributed. When it is not, the part array is not valid: the
**  routine must return an error, on all the processes, and not use the
**  number as an index.
**
**  Usage: test_scotch_dgraph_redist_part graph_file part_number
*/

#include <stdio.h>
#include <stdlib.h>
#include <mpi.h>

#include "ptscotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Dgraph       orggrafdat;
  SCOTCH_Dgraph       redgrafdat;
  SCOTCH_Num          vertglbnbr;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num *        partloctab;
  SCOTCH_Num          partval;
  FILE *              fileptr;
  int                 procglbnbr;
  int                 proclocnum;
  int                 thrdprolvl;
  int                 reduloctab[2];
  int                 reduglbtab[2];
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize MPI");
    exit (EXIT_FAILURE);
  }
  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s graph_file part_number", argv[0]);
    exit (EXIT_FAILURE);
  }
  partval = (SCOTCH_Num) atol (argv[2]);

  MPI_Comm_size (MPI_COMM_WORLD, &procglbnbr);
  MPI_Comm_rank (MPI_COMM_WORLD, &proclocnum);

  if (SCOTCH_dgraphInit (&orggrafdat, MPI_COMM_WORLD) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  fileptr = NULL;
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[1], "r")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphLoad (&orggrafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  if (fileptr != NULL)
    fclose (fileptr);
  SCOTCH_dgraphSize (&orggrafdat, &vertglbnbr, &vertlocnbr, NULL, NULL);

  if ((partloctab = malloc ((vertlocnbr + 1) * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertlocnum = 0; vertlocnum < vertlocnbr; vertlocnum ++)
    partloctab[vertlocnum] = proclocnum;
  if ((proclocnum == 0) && (vertlocnbr > 0))
    partloctab[0] = partval;

  if (SCOTCH_dgraphInit (&redgrafdat, MPI_COMM_WORLD) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize redistributed graph");
    exit (EXIT_FAILURE);
  }
  o = SCOTCH_dgraphRedist (&orggrafdat, partloctab, NULL, 0, 0, &redgrafdat); /* An error message is expected when the part is invalid */

  reduloctab[0] = (o != 0) ? 1 : 0;               /* Number of processes on which the routine failed */
  reduloctab[1] = 1;
  if (MPI_Allreduce (reduloctab, reduglbtab, 2, MPI_INT, MPI_SUM, MPI_COMM_WORLD) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }

  if ((partval >= 0) && (partval < procglbnbr)) { /* If part array is valid */
    SCOTCH_Num          redvertglbnbr;

    if (reduglbtab[0] != 0) {
      SCOTCH_errorPrint ("main: cannot redistribute graph");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_dgraphCheck (&redgrafdat) != 0) {
      SCOTCH_errorPrint ("main: invalid redistributed graph");
      exit (EXIT_FAILURE);
    }
    SCOTCH_dgraphSize (&redgrafdat, &redvertglbnbr, NULL, NULL, NULL);
    if (redvertglbnbr != vertglbnbr) {
      SCOTCH_errorPrint ("main: redistributed graph has %ld vertices, not %ld", (long) redvertglbnbr, (long) vertglbnbr);
      exit (EXIT_FAILURE);
    }
  }
  else if (reduglbtab[0] != reduglbtab[1]) {
    SCOTCH_errorPrint ("main: part number %ld accepted by %d of %d processes",
                       (long) partval, reduglbtab[1] - reduglbtab[0], reduglbtab[1]);
    exit (EXIT_FAILURE);
  }

  free (partloctab);
  SCOTCH_dgraphExit (&redgrafdat);
  SCOTCH_dgraphExit (&orggrafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
