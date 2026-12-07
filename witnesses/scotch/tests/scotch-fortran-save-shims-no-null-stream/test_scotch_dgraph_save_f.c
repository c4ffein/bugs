/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls, as a Fortran program does, one of the routines
**  that save a distributed ordering or a distributed mapping to a
**  centralized file:
**
**    order : SCOTCHFDGRAPHORDERSAVE
**    block : SCOTCHFDGRAPHORDERSAVEBLOCK
**    map   : SCOTCHFDGRAPHORDERSAVEMAP
**    tree  : SCOTCHFDGRAPHORDERSAVETREE
**    part  : SCOTCHFDGRAPHMAPSAVE
**
**  These routines are collective and only one process writes. The
**  Fortran interface takes the number of a Unix file descriptor: the
**  first process passes the one of the file, and the others pass -1,
**  the value by which a process tells the Fortran interface of the
**  distributed routines that it has no stream, as it passes NULL to
**  the C routine.
**
**  The routine must return 0 on every process, and the first process
**  must have written one line per vertex.
**
**  Usage: test_scotch_dgraph_save_f graph_file order|block|map|tree|part
*/

#include <mpi.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "ptscotch.h"

#define FILENAME                    "saved.txt"
#define PARTNBR                     4

void                        scotchfdgraphordersave_ (const SCOTCH_Dgraph * const, SCOTCH_Dordering * const, int * const, int * const);
void                        scotchfdgraphordersaveblock_ (const SCOTCH_Dgraph * const, const SCOTCH_Dordering * const, int * const, int * const);
void                        scotchfdgraphordersavemap_ (const SCOTCH_Dgraph * const, const SCOTCH_Dordering * const, int * const, int * const);
void                        scotchfdgraphordersavetree_ (const SCOTCH_Dgraph * const, const SCOTCH_Dordering * const, int * const, int * const);
void                        scotchfdgraphmapsave_ (const SCOTCH_Dgraph * const, SCOTCH_Dmapping * const, int * const, int * const);

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Dordering    ordedat;
  SCOTCH_Dmapping     mappdat;
  SCOTCH_Arch         archdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          vertglbnbr;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num *        partloctab;
  FILE *              fileptr;
  long                vertval;
  long                dataval;
  int                 proclocnum;
  int                 thrdprolvl;
  int                 filenum;                    /* Unix file descriptor given to the Fortran routine */
  int                 reva;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize MPI");
    exit (EXIT_FAILURE);
  }

  if ((argc != 3) ||
      ((strcmp (argv[2], "order") != 0) && (strcmp (argv[2], "block") != 0) &&
       (strcmp (argv[2], "map")   != 0) && (strcmp (argv[2], "tree")  != 0) &&
       (strcmp (argv[2], "part")  != 0))) {
    SCOTCH_errorPrint ("usage: %s graph_file order|block|map|tree|part", argv[0]);
    exit (EXIT_FAILURE);
  }

  MPI_Comm_rank (MPI_COMM_WORLD, &proclocnum);

  if (SCOTCH_dgraphInit (&grafdat, MPI_COMM_WORLD) != 0) {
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
  SCOTCH_dgraphSize (&grafdat, &vertglbnbr, &vertlocnbr, NULL, NULL);

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }

  partloctab = NULL;
  if (argv[2][0] == 'p') {                        /* Compute a mapping */
    if ((partloctab = malloc ((vertlocnbr + 1) * sizeof (SCOTCH_Num))) == NULL) {
      SCOTCH_errorPrint ("main: out of memory");
      exit (EXIT_FAILURE);
    }
    if ((SCOTCH_archInit  (&archdat) != 0) ||
        (SCOTCH_archCmplt (&archdat, PARTNBR) != 0)) {
      SCOTCH_errorPrint ("main: cannot build target architecture");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_dgraphMapInit (&grafdat, &mappdat, &archdat, partloctab) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize mapping");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_dgraphMapCompute (&grafdat, &mappdat, &stradat) != 0) {
      SCOTCH_errorPrint ("main: cannot map graph");
      exit (EXIT_FAILURE);
    }
  }
  else {                                          /* Compute an ordering */
    if (SCOTCH_dgraphOrderInit (&grafdat, &ordedat) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize ordering");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_dgraphOrderCompute (&grafdat, &ordedat, &stradat) != 0) {
      SCOTCH_errorPrint ("main: cannot order graph");
      exit (EXIT_FAILURE);
    }
  }

  filenum = -1;                                   /* Only the first process has a file */
  if ((proclocnum == 0) &&
      ((filenum = open (FILENAME, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0)) {
    SCOTCH_errorPrint ("main: cannot open output file");
    exit (EXIT_FAILURE);
  }

  reva = -1;
  switch (argv[2][0]) {
    case 'o' :
      scotchfdgraphordersave_ (&grafdat, &ordedat, &filenum, &reva);
      break;
    case 'b' :
      scotchfdgraphordersaveblock_ (&grafdat, &ordedat, &filenum, &reva);
      break;
    case 'm' :
      scotchfdgraphordersavemap_ (&grafdat, &ordedat, &filenum, &reva);
      break;
    case 't' :
      scotchfdgraphordersavetree_ (&grafdat, &ordedat, &filenum, &reva);
      break;
    default :
      scotchfdgraphmapsave_ (&grafdat, &mappdat, &filenum, &reva);
  }
  if (reva != 0) {                                /* Other processes may be waiting for this one: leaving ends them all */
    SCOTCH_errorPrint ("main: Fortran save routine (%s) returned %d on process %d, which passed file descriptor %d",
                       argv[2], reva, proclocnum, filenum);
    exit (EXIT_FAILURE);
  }

  if (proclocnum == 0) {
    close (filenum);

    if ((fileptr = fopen (FILENAME, "r")) == NULL) {
      SCOTCH_errorPrint ("main: cannot read back output file");
      exit (EXIT_FAILURE);
    }
    if (argv[2][0] == 'b') {                      /* Block ordering: version number, number of blocks, number of vertices */
      if ((fscanf (fileptr, "%ld%ld%ld", &dataval, &dataval, &vertval) != 3) ||
          (vertval != (long) vertglbnbr)) {
        SCOTCH_errorPrint ("main: saved block ordering is not the one of the %ld vertices of the graph", (long) vertglbnbr);
        exit (EXIT_FAILURE);
      }
    }
    else {                                        /* Number of vertices, then one line per vertex */
      if ((fscanf (fileptr, "%ld", &vertval) != 1) ||
          (vertval != (long) vertglbnbr)) {
        SCOTCH_errorPrint ("main: saved file does not start with the number of vertices of the graph");
        exit (EXIT_FAILURE);
      }
      for (vertnum = 0; vertnum < vertglbnbr; vertnum ++) {
        if (fscanf (fileptr, "%ld%ld", &vertval, &dataval) != 2) {
          SCOTCH_errorPrint ("main: saved file has %ld lines for %ld vertices", (long) vertnum, (long) vertglbnbr);
          exit (EXIT_FAILURE);
        }
      }
    }
    fclose (fileptr);
  }

  if (argv[2][0] == 'p') {
    SCOTCH_dgraphMapExit (&grafdat, &mappdat);
    SCOTCH_archExit      (&archdat);
    free (partloctab);
  }
  else
    SCOTCH_dgraphOrderExit (&grafdat, &ordedat);
  SCOTCH_stratExit  (&stradat);
  SCOTCH_dgraphExit (&grafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
