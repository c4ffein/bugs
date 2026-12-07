/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a distributed graph of three vertices and no edge,
**  maps it onto a complete graph of two vertices, and checks what
**  SCOTCH_dgraphMapView() prints for it: with no edge there is no
**  communication to describe, and the view must hold no ratio whose
**  divisor is the number of edges or the sum of their loads, that is,
**  no "nan" nor "inf". A view with no line at all, which is what
**  SCOTCH_graphMapView() gives for such a graph, is valid.
**
**  Usage: test_scotch_dgraph_map_view_edgeless
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ptscotch.h"

#define VERTGLBNBR                  3
#define LINESIZ                     256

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
  MPI_Comm            proccomm;
  int                 procglbnbr;
  int                 proclocnum;
  SCOTCH_Arch         archdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Dmapping     mappdat;
  SCOTCH_Num          vertloctab[VERTGLBNBR + 1];
  SCOTCH_Num          edgeloctab[1];              /* No edge; never read */
  SCOTCH_Num          partloctab[VERTGLBNBR];
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertlocnum;
  FILE *              fileptr;
  char                linetab[LINESIZ];
  int                 o;
#ifdef SCOTCH_PTHREAD
  int                 thrdprolvl;
#endif /* SCOTCH_PTHREAD */

  SCOTCH_errorProg (argv[0]);

#ifdef SCOTCH_PTHREAD
  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize (1)");
    exit (EXIT_FAILURE);
  }
#else /* SCOTCH_PTHREAD */
  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize (2)");
    exit (EXIT_FAILURE);
  }
#endif /* SCOTCH_PTHREAD */

  if (argc != 1) {
    SCOTCH_errorPrint ("usage: %s", argv[0]);
    exit (EXIT_FAILURE);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  SCOTCH_randomProc (proclocnum);                 /* Record process number to initialize pseudo-random seed */

  vertlocnbr = (VERTGLBNBR * (proclocnum + 1)) / procglbnbr - /* Vertices are distributed by blocks */
               (VERTGLBNBR * proclocnum) / procglbnbr;
  for (vertlocnum = 0; vertlocnum <= vertlocnbr; vertlocnum ++)
    vertloctab[vertlocnum] = 0;
  edgeloctab[0] = 0;

  if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphBuild (&grafdat, 0, vertlocnbr, vertlocnbr, vertloctab, NULL, NULL, NULL,
                          0, 0, edgeloctab, NULL, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphCheck (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid graph");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archCmplt (&archdat, 2) != 0) {
    SCOTCH_errorPrint ("main: cannot create architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphMapInit (&grafdat, &mappdat, &archdat, partloctab) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mapping");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphMapCompute (&grafdat, &mappdat, &stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot compute mapping");
    exit (EXIT_FAILURE);
  }

  fileptr = NULL;
  if ((proclocnum == 0) &&
      ((fileptr = tmpfile ()) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open temporary file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphMapView (&grafdat, &mappdat, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot view mapping");
    exit (EXIT_FAILURE);
  }

  o = EXIT_SUCCESS;
  if (proclocnum == 0) {
    rewind (fileptr);
    while (fgets (linetab, LINESIZ, fileptr) != NULL) {
      if ((strstr (linetab, "nan") != NULL) ||
          (strstr (linetab, "inf") != NULL)) {
        char *              charptr;

        linetab[strcspn (linetab, "\n")] = '\0';
        for (charptr = linetab; *charptr != '\0'; charptr ++) { /* Tabulations of the view are spaces in the message */
          if (*charptr == '\t')
            *charptr = ' ';
        }
        SCOTCH_errorPrint ("main: undefined value in view of a graph without edges: \"%s\"", linetab);
        o = EXIT_FAILURE;
        break;
      }
    }
    fclose (fileptr);
  }
  if (MPI_Bcast (&o, 1, MPI_INT, 0, proccomm) != MPI_SUCCESS) { /* All processes end with the result of the check */
    SCOTCH_errorPrint ("main: cannot communicate");
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphMapExit (&grafdat, &mappdat);
  SCOTCH_dgraphExit    (&grafdat);
  SCOTCH_stratExit     (&stradat);
  SCOTCH_archExit      (&archdat);

  MPI_Finalize ();
  exit (o);
}
