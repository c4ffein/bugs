/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test orders a distributed graph with the default strategy,
**  saves the ordering with one of the four routines that write a
**  distributed ordering, and reads back what the first process wrote:
**
**    order : SCOTCH_dgraphOrderSave()      vertex, index in the ordering
**    map   : SCOTCH_dgraphOrderSaveMap()   vertex, column block
**    tree  : SCOTCH_dgraphOrderSaveTree()  vertex, father of its column block
**    block : SCOTCH_dgraphOrderSaveBlock() ranges of the column blocks, permutation
**
**  The file must describe the vertices of the graph: as many lines as
**  there are vertices, each of them named by its label when the graph
**  has labels and by its index when it has none, in the order of the
**  graph; for "order", the second column names every vertex once; for
**  "block", the ranges cover the vertices and the permutation is one.
**
**  When the ordering file is "full", the ordering is written to
**  /dev/full through a buffer smaller than it: some writes fail on the
**  way, and the routine must return an error on the process that
**  writes.
**
**  Usage: test_scotch_dgraph_order_save graph_file order|map|tree|block ordering_file|full
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ptscotch.h"

#define FULLBUFFSIZ                 256           /* Size of the buffer of the stream of the full device */

static char                 fullbufftab[FULLBUFFSIZ];

/* This routine reads back an ordering saved in
** one of the three formats that have one line
** per vertex. It returns only if the file
** describes the vertices of the graph.
*/

static
void
orderCheckLines (
FILE * const                fileptr,
const char * const          typeptr,              /* "order", "map" or "tree"                   */
const SCOTCH_Num            baseval,
const SCOTCH_Num            vertnbr,
const SCOTCH_Num * const    vlbltab)              /* Labels of the vertices, or NULL if no labels */
{
  SCOTCH_Num          vertnum;
  int *               flagtab;                    /* Number of times each vertex is named in the second column */
  long                vertval;
  long                vlblval;
  long                dataval;

  if ((flagtab = calloc (vertnbr, sizeof (int))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory (2)");
    exit (EXIT_FAILURE);
  }

  if ((fscanf (fileptr, "%ld", &vertval) != 1) ||
      (vertval != (long) vertnbr)) {
    SCOTCH_errorPrint ("main: saved %s does not start with the number of vertices of the graph", typeptr);
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
    if (fscanf (fileptr, "%ld%ld", &vlblval, &dataval) != 2) {
      SCOTCH_errorPrint ("main: saved %s has no line for vertex %ld", typeptr, (long) (vertnum + baseval));
      exit (EXIT_FAILURE);
    }
    vertval = (vlbltab != NULL) ? (long) vlbltab[vertnum] : (long) (vertnum + baseval);
    if (vlblval != vertval) {
      SCOTCH_errorPrint ("main: saved %s names vertex %ld as %ld instead of %ld", typeptr, (long) (vertnum + baseval), vlblval, vertval);
      exit (EXIT_FAILURE);
    }
    if (strcmp (typeptr, "order") == 0) {         /* Second column names the vertex of that rank */
      SCOTCH_Num          vertend;

      if (vlbltab != NULL) {
        for (vertend = 0; vertend < vertnbr; vertend ++) {
          if ((long) vlbltab[vertend] == dataval)
            break;
        }
      }
      else
        vertend = (SCOTCH_Num) dataval - baseval;
      if ((vertend < 0) || (vertend >= vertnbr) || (flagtab[vertend] ++ != 0)) {
        SCOTCH_errorPrint ("main: saved order is not a permutation of the vertices (%ld, for vertex %ld)", dataval, vertval);
        exit (EXIT_FAILURE);
      }
    }
  }

  free (flagtab);
}

/* This routine reads back an ordering saved in
** block format. It returns only if the file
** describes column blocks that cover the vertices
** of the graph, and a permutation of them.
*/

static
void
orderCheckBlock (
FILE * const                fileptr,
const SCOTCH_Num            baseval,
const SCOTCH_Num            vertnbr)
{
  SCOTCH_Num          vertnum;
  int *               flagtab;
  long                versval;
  long                cblknbr;
  long                cblknum;
  long                vertval;
  long                rangval;
  long                rangold;
  long                permval;

  if ((flagtab = calloc (vertnbr, sizeof (int))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory (3)");
    exit (EXIT_FAILURE);
  }

  if ((fscanf (fileptr, "%ld%ld%ld", &versval, &cblknbr, &vertval) != 3) ||
      (versval != 0) || (cblknbr < 1) || (cblknbr > (long) vertnbr) || (vertval != (long) vertnbr)) {
    SCOTCH_errorPrint ("main: saved block ordering has an invalid header");
    exit (EXIT_FAILURE);
  }
  for (cblknum = 0, rangold = (long) baseval - 1; cblknum <= cblknbr; cblknum ++, rangold = rangval) {
    if ((fscanf (fileptr, "%ld", &rangval) != 1) ||
        (rangval <= rangold) ||
        ((cblknum == 0) && (rangval != (long) baseval))) {
      SCOTCH_errorPrint ("main: saved block ordering has an invalid range array (block %ld)", cblknum);
      exit (EXIT_FAILURE);
    }
  }
  if (rangold != (long) (baseval + vertnbr)) {
    SCOTCH_errorPrint ("main: column blocks of saved block ordering do not cover the vertices");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
    if ((fscanf (fileptr, "%ld", &permval) != 1) ||
        (permval < (long) baseval) || (permval >= (long) (baseval + vertnbr)) ||
        (flagtab[permval - baseval] ++ != 0)) {
      SCOTCH_errorPrint ("main: saved block ordering does not hold a permutation (vertex %ld)", (long) (vertnum + baseval));
      exit (EXIT_FAILURE);
    }
  }

  free (flagtab);
}

/*********************/
/*                   */
/* The main routine. */
/*                   */
/*********************/

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Dgraph       dgrfdat;
  SCOTCH_Graph        cgrfdat;                    /* Same graph, centralized on process 0, for its labels */
  SCOTCH_Dordering    ordedat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num *        vlbltab;
  FILE *              fileptr;
  int                 proclocnum;
  int                 thrdprolvl;
  int                 fullval;                    /* Whether the ordering is written to a full device */
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize MPI");
    exit (EXIT_FAILURE);
  }

  if ((argc != 4) ||
      ((strcmp (argv[2], "order") != 0) && (strcmp (argv[2], "map")   != 0) &&
       (strcmp (argv[2], "tree")  != 0) && (strcmp (argv[2], "block") != 0))) {
    SCOTCH_errorPrint ("usage: %s graph_file order|map|tree|block ordering_file|full", argv[0]);
    exit (EXIT_FAILURE);
  }
  fullval = (strcmp (argv[3], "full") == 0);

  MPI_Comm_rank (MPI_COMM_WORLD, &proclocnum);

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

  if (SCOTCH_dgraphInit (&dgrfdat, MPI_COMM_WORLD) != 0) {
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

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphOrderInit (&dgrfdat, &ordedat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize ordering");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphOrderCompute (&dgrfdat, &ordedat, &stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot order graph");
    exit (EXIT_FAILURE);
  }

  fileptr = NULL;
  if (proclocnum == 0) {                          /* First process writes */
    if (fullval != 0) {
      if ((fileptr = fopen ("/dev/full", "w")) == NULL) {
        SCOTCH_errorPrint ("main: no full device to write to");
        MPI_Abort (MPI_COMM_WORLD, 77);
      }
      setvbuf (fileptr, fullbufftab, _IOFBF, FULLBUFFSIZ); /* Writes fail as soon as the ordering no longer fits */
    }
    else if ((fileptr = fopen (argv[3], "w+")) == NULL) {
      SCOTCH_errorPrint ("main: cannot open ordering file");
      exit (EXIT_FAILURE);
    }
  }

  switch (argv[2][0]) {
    case 'o' :
      o = SCOTCH_dgraphOrderSave (&dgrfdat, &ordedat, fileptr);
      break;
    case 'm' :
      o = SCOTCH_dgraphOrderSaveMap (&dgrfdat, &ordedat, fileptr);
      break;
    case 't' :
      o = SCOTCH_dgraphOrderSaveTree (&dgrfdat, &ordedat, fileptr);
      break;
    default :
      o = SCOTCH_dgraphOrderSaveBlock (&dgrfdat, &ordedat, fileptr);
  }

  if (fullval != 0) {
    if ((proclocnum == 0) && (o == 0)) {
      SCOTCH_errorPrint ("main: no error returned for the %s that the full device did not take", argv[2]);
      exit (EXIT_FAILURE);
    }
  }
  else {
    if (o != 0) {
      SCOTCH_errorPrint ("main: cannot save %s", argv[2]);
      exit (EXIT_FAILURE);
    }
    if (proclocnum == 0) {
      rewind (fileptr);
      if (argv[2][0] == 'b')
        orderCheckBlock (fileptr, baseval, vertnbr);
      else
        orderCheckLines (fileptr, argv[2], baseval, vertnbr, vlbltab);
    }
  }
  if (fileptr != NULL)
    fclose (fileptr);

  SCOTCH_dgraphOrderExit (&dgrfdat, &ordedat);
  SCOTCH_stratExit       (&stradat);
  SCOTCH_dgraphExit      (&dgrfdat);
  if (proclocnum == 0)
    SCOTCH_graphExit (&cgrfdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
