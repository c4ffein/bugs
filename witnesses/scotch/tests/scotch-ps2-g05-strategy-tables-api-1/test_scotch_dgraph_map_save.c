/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test computes the mapping of a distributed graph onto a
**  complete graph with the mapping strategy given on the command
**  line, saves it, and checks that the saved mapping gives every
**  vertex a part of the target. A strategy that cannot produce a
**  mapping may be refused by SCOTCH_dgraphMapCompute(); once the
**  mapping is said to be computed, it must be possible to save it.
**
**  Usage: test_scotch_dgraph_map_save graph_file part_nbr strategy mapping_file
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
  MPI_Comm            proccomm;
  int                 proclocnum;                 /* Number of this process */
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Dmapping     mappdat;
  SCOTCH_Arch         archdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          partnbr;
  SCOTCH_Num          vertglbnbr;
  FILE *              fileptr;
  long                vertnbr;
  long                vertnum;
  long                vlblval;
  long                partval;
  int                 thrdprolvl;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize MPI");
    exit (EXIT_FAILURE);
  }

  if (argc != 5) {
    SCOTCH_errorPrint ("usage: %s graph_file part_nbr strategy mapping_file", argv[0]);
    exit (EXIT_FAILURE);
  }
  partnbr = (SCOTCH_Num) atol (argv[2]);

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
  SCOTCH_dgraphSize (&grafdat, &vertglbnbr, NULL, NULL, NULL);

  if ((SCOTCH_archInit (&archdat) != 0) ||
      (SCOTCH_archCmplt (&archdat, partnbr) != 0)) {
    SCOTCH_errorPrint ("main: cannot create target architecture");
    exit (EXIT_FAILURE);
  }
  if ((SCOTCH_stratInit (&stradat) != 0) ||
      (SCOTCH_stratDgraphMap (&stradat, argv[3]) != 0)) {
    SCOTCH_errorPrint ("main: cannot build mapping strategy");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_dgraphMapInit (&grafdat, &mappdat, &archdat, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mapping");
    exit (EXIT_FAILURE);
  }
  o = SCOTCH_dgraphMapCompute (&grafdat, &mappdat, &stradat);
  if (o == 0) {                                   /* A mapping which is said to be computed can be saved */
    fileptr = NULL;
    if ((proclocnum == 0) &&
        ((fileptr = fopen (argv[4], "w")) == NULL)) {
      SCOTCH_errorPrint ("main: cannot open mapping file");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_dgraphMapSave (&grafdat, &mappdat, fileptr) != 0) {
      SCOTCH_errorPrint ("main: cannot save mapping");
      exit (EXIT_FAILURE);
    }
    if (fileptr != NULL)
      fclose (fileptr);

    if (proclocnum == 0) {                        /* Every vertex must be in the file, with a part of the target */
      if ((fileptr = fopen (argv[4], "r")) == NULL) {
        SCOTCH_errorPrint ("main: cannot read mapping file");
        exit (EXIT_FAILURE);
      }
      if ((fscanf (fileptr, "%ld", &vertnbr) != 1) ||
          (vertnbr != (long) vertglbnbr)) {
        SCOTCH_errorPrint ("main: invalid number of vertices in mapping file");
        exit (EXIT_FAILURE);
      }
      for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
        if (fscanf (fileptr, "%ld%ld", &vlblval, &partval) != 2) {
          SCOTCH_errorPrint ("main: mapping file holds %ld vertices out of %ld", vertnum, vertnbr);
          exit (EXIT_FAILURE);
        }
        if ((partval < 0) || (partval >= (long) partnbr)) {
          SCOTCH_errorPrint ("main: vertex %ld is mapped onto part %ld, out of %ld parts", vlblval, partval, (long) partnbr);
          exit (EXIT_FAILURE);
        }
      }
      fclose (fileptr);
    }
  }
  else if (proclocnum == 0)
    printf ("mapping strategy refused\n");

  SCOTCH_dgraphMapExit (&grafdat, &mappdat);
  SCOTCH_stratExit (&stradat);
  SCOTCH_archExit (&archdat);
  SCOTCH_dgraphExit (&grafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
