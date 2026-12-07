/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads a distributed graph with SCOTCH_dgraphLoad() while
**  the preloaded allocation shim (allocshim.c) makes an allocation of
**  the library fail on one process.  The load must fail on every
**  process, and SCOTCH_dgraphExit() must then leave no memory allocated.
**
**  The graph is read from one centralized file, by the first process,
**  or from one file per process when the file name bears "%r", which
**  stands for the rank of the process.
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ptscotch.h"

extern void                 fi_track            (int) __attribute__ ((weak));
extern long                 fi_live             (void) __attribute__ ((weak));

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 proclocnum;
  SCOTCH_Dgraph       grafdat;
  FILE *              fileptr;
  char *              charptr;
  long                bloknbr;
  int                 o;
#ifdef SCOTCH_PTHREAD
  int                 thrdprolvl;
#endif /* SCOTCH_PTHREAD */

  SCOTCH_errorProg (argv[0]);

#ifdef SCOTCH_PTHREAD
  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
#else /* SCOTCH_PTHREAD */
  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {
#endif /* SCOTCH_PTHREAD */
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }
  if ((fi_track == NULL) || (fi_live == NULL)) {  /* Nothing can be counted without the shim */
    MPI_Finalize ();
    exit (77);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_rank (proccomm, &proclocnum);

  fileptr = NULL;
  if ((charptr = strstr (argv[1], "%r")) != NULL) { /* If one file per process */
    char *              nameptr;

    if ((nameptr = malloc (strlen (argv[1]) + 16)) == NULL) {
      SCOTCH_errorPrint ("main: out of memory");
      exit (EXIT_FAILURE);
    }
    sprintf (nameptr, "%.*s%d%s", (int) (charptr - argv[1]), argv[1], proclocnum, charptr + 2);
    if ((fileptr = fopen (nameptr, "r")) == NULL) {
      SCOTCH_errorPrint ("main: cannot open graph file (1)");
      exit (EXIT_FAILURE);
    }
    free (nameptr);
  }
  else if ((proclocnum == 0) &&
           ((fileptr = fopen (argv[1], "r")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open graph file (2)");
    exit (EXIT_FAILURE);
  }

  fi_track (1);                                   /* Record the blocks allocated by the library from now on */

  if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  o = SCOTCH_dgraphLoad (&grafdat, fileptr, -1, 0);
  SCOTCH_dgraphExit (&grafdat);

  fi_track (0);
  bloknbr = fi_live ();

  if (fileptr != NULL)
    fclose (fileptr);

  if (o == 0) {
    SCOTCH_errorPrint ("main: graph loaded although an allocation failed");
    exit (EXIT_FAILURE);
  }
  if (bloknbr != 0) {
    SCOTCH_errorPrint ("main: %ld memory blocks still allocated after the failed load and SCOTCH_dgraphExit", bloknbr);
    exit (EXIT_FAILURE);
  }

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
