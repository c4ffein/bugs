/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks that SCOTCH_dgraphCheck() refuses invalid edge
**  arrays. The graph is a ring with edge loads, each process holding
**  two consecutive vertices out of the four global numbers that it
**  reserves (vertlocmax is 4): global numbering has a hole of two
**  numbers after the vertices of each process.
**
**  The valid graph must be accepted. Then one defect is put into it,
**  and the graph must be refused on every process.
**
**  Usage: test_scotch_dgraph_check_reject range|hole|zero|negative
**    range    : one more edge on the first process, the end of which
**               is above the global numbers of all processes
**    hole     : one more edge on the first process, the end of which
**               is a number of the hole of that process
**    zero     : all edge loads are 0
**    negative : all edge loads are -3
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ptscotch.h"

#define BASEVAL                     1
#define VERTLOCNBR                  2
#define VERTLOCMAX                  4
#define EDGELOCMAX                  (2 * VERTLOCNBR + 1)

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 procglbnbr;
  int                 proclocnum;
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Num          vertloctab[VERTLOCNBR + 1];
  SCOTCH_Num          edgeloctab[EDGELOCMAX];
  SCOTCH_Num          edloloctab[EDGELOCMAX];
  SCOTCH_Num          edgelocnbr;
  SCOTCH_Num          edgelocnum;
  SCOTCH_Num          edgebadend;                 /* End of the edge to add, if any */
  SCOTCH_Num          edlobadval;                 /* Load of all edges, if not 0    */
  const char *        nameptr;
  int                 passnum;
  int                 thrdprolvl;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);
  if (procglbnbr < 2) {
    SCOTCH_errorPrint ("main: at least two processes are needed");
    exit (EXIT_FAILURE);
  }

  edgebadend = -1;
  edlobadval = 1;
  nameptr    = NULL;
  if (argc == 2) {
    if (strcmp (argv[1], "range") == 0) {
      edgebadend = BASEVAL + VERTLOCMAX * procglbnbr + 7;
      nameptr    = "an edge end out of range";
    }
    else if (strcmp (argv[1], "hole") == 0) {
      edgebadend = BASEVAL + VERTLOCNBR;          /* First number of the hole of the first process */
      nameptr    = "an edge end in a numbering hole";
    }
    else if (strcmp (argv[1], "zero") == 0) {
      edlobadval = 0;
      nameptr    = "edge loads of 0";
    }
    else if (strcmp (argv[1], "negative") == 0) {
      edlobadval = -3;
      nameptr    = "negative edge loads";
    }
  }
  if (nameptr == NULL) {
    SCOTCH_errorPrint ("usage: %s range|hole|zero|negative", argv[0]);
    exit (EXIT_FAILURE);
  }

  for (passnum = 0; passnum < 2; passnum ++) {    /* The valid graph, then the invalid one */
    SCOTCH_Num          vertglbnum;               /* Global number of first local vertex   */
    int                 reduloctab[1];
    int                 reduglbtab[1];

    vertglbnum = BASEVAL + VERTLOCMAX * proclocnum;
    edgelocnbr = 0;
    vertloctab[0] = BASEVAL + edgelocnbr;         /* First vertex: second vertex of previous process, then second local vertex */
    edloloctab[edgelocnbr]    = 3;
    edgeloctab[edgelocnbr ++] = BASEVAL + VERTLOCMAX * ((proclocnum + procglbnbr - 1) % procglbnbr) + 1;
    edloloctab[edgelocnbr]    = 2;
    edgeloctab[edgelocnbr ++] = vertglbnum + 1;
    if ((passnum > 0) && (edgebadend >= 0) && (proclocnum == 0)) {
      edloloctab[edgelocnbr]    = 1;
      edgeloctab[edgelocnbr ++] = edgebadend;
    }
    vertloctab[1] = BASEVAL + edgelocnbr;         /* Second vertex: first local vertex, then first vertex of next process */
    edloloctab[edgelocnbr]    = 2;
    edgeloctab[edgelocnbr ++] = vertglbnum;
    edloloctab[edgelocnbr]    = 3;
    edgeloctab[edgelocnbr ++] = BASEVAL + VERTLOCMAX * ((proclocnum + 1) % procglbnbr);
    vertloctab[2] = BASEVAL + edgelocnbr;
    if ((passnum > 0) && (edlobadval < 1)) {
      for (edgelocnum = 0; edgelocnum < edgelocnbr; edgelocnum ++)
        edloloctab[edgelocnum] = edlobadval;
    }

    if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize graph");
      exit (EXIT_FAILURE);
    }
    reduloctab[0] = SCOTCH_dgraphBuild (&grafdat, BASEVAL, VERTLOCNBR, VERTLOCMAX, vertloctab, NULL, NULL, NULL,
                                        edgelocnbr, edgelocnbr, edgeloctab, NULL, edloloctab);
    if (MPI_Allreduce (reduloctab, reduglbtab, 1, MPI_INT, MPI_MAX, proccomm) != MPI_SUCCESS) {
      SCOTCH_errorPrint ("main: communication error");
      exit (EXIT_FAILURE);
    }

    if (passnum == 0) {
      if ((reduglbtab[0] != 0) || (SCOTCH_dgraphCheck (&grafdat) != 0)) {
        SCOTCH_errorPrint ("main: valid graph refused");
        exit (EXIT_FAILURE);
      }
    }
    else if ((reduglbtab[0] == 0) &&              /* If the build did not refuse the graph, the check must */
             (SCOTCH_dgraphCheck (&grafdat) == 0)) {
      SCOTCH_errorPrint ("main: graph accepted with %s", nameptr);
      exit (EXIT_FAILURE);
    }

    SCOTCH_dgraphExit (&grafdat);
  }

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
