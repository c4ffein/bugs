/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test maps a distributed graph onto a complete graph of the
**  given number of vertices, with the default mapping strategy or
**  with the one given on the command line, and saves the mapping with
**  SCOTCH_dgraphMapSave().
**
**  The mapping must be one: every process gets, for each of its
**  vertices, a vertex of the target. The file that the first process
**  writes must be this mapping: it names every vertex of the graph
**  once, by its label when the graph has labels and by its index when
**  it has none, with the part that the process which holds the vertex
**  got for it.
**
**  Usage: test_scotch_dgraph_map_save graph_file part_nbr mapping_file [strategy]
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
  int                 thrdprolvl;
  SCOTCH_Dgraph       dgrfdat;
  SCOTCH_Graph        cgrfdat;                    /* Same graph, centralized on process 0, for its labels */
  SCOTCH_Arch         archdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Dmapping     dmapdat;
  SCOTCH_Num          partnbr;
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnbr;                    /* Number of vertices of centralized graph */
  SCOTCH_Num *        vlbltab;
  SCOTCH_Num          vertglbnbr;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num *        partloctab;
  SCOTCH_Num *        partglbtab;
  int *               sizetab;                    /* Sizes of local part arrays, in bytes */
  int *               disptab;
  int                 sizeval;
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize MPI");
    exit (EXIT_FAILURE);
  }

  if ((argc != 4) && (argc != 5)) {
    SCOTCH_errorPrint ("usage: %s graph_file part_nbr mapping_file [strategy]", argv[0]);
    exit (EXIT_FAILURE);
  }
  partnbr = (SCOTCH_Num) atol (argv[2]);

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  baseval = 0;
  vertnbr = 0;
  vlbltab = NULL;
  if (proclocnum == 0) {
    if (SCOTCH_graphInit (&cgrfdat) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize centralized graph");
      exit (EXIT_FAILURE);
    }
    if ((fileptr = fopen (argv[1], "r")) == NULL) {
      SCOTCH_errorPrint ("main: cannot open graph file (1)");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_graphLoad (&cgrfdat, fileptr, -1, 0) != 0) {
      SCOTCH_errorPrint ("main: cannot load centralized graph");
      exit (EXIT_FAILURE);
    }
    fclose (fileptr);
    SCOTCH_graphData (&cgrfdat, &baseval, &vertnbr, NULL, NULL, NULL, &vlbltab, NULL, NULL, NULL);
  }

  if (SCOTCH_dgraphInit (&dgrfdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize distributed graph");
    exit (EXIT_FAILURE);
  }
  fileptr = NULL;
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[1], "r")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open graph file (2)");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphLoad (&dgrfdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load distributed graph");
    exit (EXIT_FAILURE);
  }
  if (fileptr != NULL)
    fclose (fileptr);
  SCOTCH_dgraphSize (&dgrfdat, &vertglbnbr, &vertlocnbr, NULL, NULL);

  if ((SCOTCH_archInit  (&archdat)          != 0) ||
      (SCOTCH_archCmplt (&archdat, partnbr) != 0)) {
    SCOTCH_errorPrint ("main: cannot create architecture");
    exit (EXIT_FAILURE);
  }
  if ((SCOTCH_stratInit (&stradat) != 0) ||
      ((argc == 5) && (SCOTCH_stratDgraphMap (&stradat, argv[4]) != 0))) {
    SCOTCH_errorPrint ("main: cannot build mapping strategy");
    exit (EXIT_FAILURE);
  }

  if ((partloctab = malloc ((vertlocnbr + 1) * sizeof (SCOTCH_Num))) == NULL) { /* A process may hold no vertex */
    SCOTCH_errorPrint ("main: out of memory (1)");
    exit (EXIT_FAILURE);
  }
  for (vertlocnum = 0; vertlocnum < vertlocnbr; vertlocnum ++)
    partloctab[vertlocnum] = -1;

  if (SCOTCH_dgraphMapInit (&dgrfdat, &dmapdat, &archdat, partloctab) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mapping");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphMapCompute (&dgrfdat, &dmapdat, &stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot compute mapping");
    exit (EXIT_FAILURE);
  }
  for (vertlocnum = 0; vertlocnum < vertlocnbr; vertlocnum ++) {
    if ((partloctab[vertlocnum] < 0) || (partloctab[vertlocnum] >= partnbr)) {
      SCOTCH_errorPrint ("main: local vertex %ld is mapped onto %ld, which is not a vertex of the target",
                         (long) vertlocnum, (long) partloctab[vertlocnum]);
      exit (EXIT_FAILURE);
    }
  }

  partglbtab = NULL;                              /* Gather mapping on process 0, as bytes: vertices are numbered by process */
  sizetab    = NULL;
  disptab    = NULL;
  if (proclocnum == 0) {
    if (((partglbtab = malloc ((vertglbnbr + 1) * sizeof (SCOTCH_Num))) == NULL) ||
        ((sizetab    = malloc (procglbnbr * 2   * sizeof (int)))        == NULL)) {
      SCOTCH_errorPrint ("main: out of memory (2)");
      exit (EXIT_FAILURE);
    }
    disptab = sizetab + procglbnbr;
  }
  sizeval = (int) (vertlocnbr * sizeof (SCOTCH_Num));
  if (MPI_Gather (&sizeval, 1, MPI_INT, sizetab, 1, MPI_INT, 0, proccomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: communication error (1)");
    exit (EXIT_FAILURE);
  }
  if (proclocnum == 0) {
    int                 procnum;

    for (procnum = 0, sizeval = 0; procnum < procglbnbr; procnum ++) {
      disptab[procnum] = sizeval;
      sizeval += sizetab[procnum];
    }
  }
  if (MPI_Gatherv (partloctab, (int) (vertlocnbr * sizeof (SCOTCH_Num)), MPI_BYTE,
                   partglbtab, sizetab, disptab, MPI_BYTE, 0, proccomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: communication error (2)");
    exit (EXIT_FAILURE);
  }

  fileptr = NULL;
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[3], "w+")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open mapping file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphMapSave (&dgrfdat, &dmapdat, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot save mapping");
    exit (EXIT_FAILURE);
  }

  if (proclocnum == 0) {                          /* Read back what was saved */
    SCOTCH_Num          vertnum;
    int *               flagtab;                  /* Number of times each vertex is named */
    long                vertval;
    long                vlblval;
    long                partval;

    if ((flagtab = calloc (vertnbr, sizeof (int))) == NULL) {
      SCOTCH_errorPrint ("main: out of memory (3)");
      exit (EXIT_FAILURE);
    }
    rewind (fileptr);
    if ((fscanf (fileptr, "%ld", &vertval) != 1) ||
        (vertval != (long) vertnbr)) {
      SCOTCH_errorPrint ("main: saved mapping does not start with the number of vertices of the graph");
      exit (EXIT_FAILURE);
    }
    for (vertval = 0; vertval < (long) vertnbr; vertval ++) {
      if (fscanf (fileptr, "%ld%ld", &vlblval, &partval) != 2) {
        SCOTCH_errorPrint ("main: saved mapping has %ld lines for %ld vertices", vertval, (long) vertnbr);
        exit (EXIT_FAILURE);
      }
      if (vlbltab != NULL) {
        for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
          if ((long) vlbltab[vertnum] == vlblval)
            break;
        }
      }
      else
        vertnum = (SCOTCH_Num) vlblval - baseval;
      if ((vertnum < 0) || (vertnum >= vertnbr) || (flagtab[vertnum] ++ != 0)) {
        SCOTCH_errorPrint ("main: saved mapping does not name every vertex of the graph once (%ld)", vlblval);
        exit (EXIT_FAILURE);
      }
      if (partval != (long) partglbtab[vertnum]) {
        SCOTCH_errorPrint ("main: saved mapping maps vertex %ld onto %ld instead of %ld", vlblval, partval, (long) partglbtab[vertnum]);
        exit (EXIT_FAILURE);
      }
    }
    fclose (fileptr);
    free   (flagtab);
    free   (sizetab);
    free   (partglbtab);
    SCOTCH_graphExit (&cgrfdat);
  }

  SCOTCH_dgraphMapExit (&dgrfdat, &dmapdat);
  SCOTCH_dgraphExit    (&dgrfdat);
  SCOTCH_stratExit     (&stradat);
  SCOTCH_archExit      (&archdat);
  free (partloctab);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
