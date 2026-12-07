/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks that a library compiled with SCOTCH_DEBUG_VDGRAPH2
**  warns when the parallel multilevel separation method finds no
**  valid separation in the coarser graph.  It orders a distributed
**  graph by nested dissection with a multilevel separation strategy
**  the coarsest-level method of which puts all vertices in part 0, so
**  that no coarser graph ever holds a valid separation, and checks
**  that vdgraphSeparateMlUncoarsen() said so.
**
**  The warning routine of the library is replaced by the one below,
**  which counts the warnings of vdgraphSeparateMlUncoarsen().
**
**  It is run by check.sh, against vdgraph_separate_ml.c compiled with
**  SCOTCH_DEBUG_VDGRAPH2: without that macro the library never warns.
*/

#include <mpi.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ptscotch.h"

#define WARNSTR                     "vdgraphSeparateMlUncoarsen: no valid partition"
#define STRASTR                     "n{sep=m{vert=20,low=z,asc=z,fold=n},ole=s,ose=s,osq=s}"

static int                  warnnbr = 0;          /* Number of warnings of interest */

/* This routine replaces the warning routine
** of the libptscotcherr library.
** It returns:
** - void  : in all cases.
*/

void
SCOTCH_errorPrintW (
const char * const          errstr,
...)
{
  char                bufftab[256];
  va_list             errlist;

  va_start  (errlist, errstr);
  vsnprintf (bufftab, sizeof (bufftab), errstr, errlist);
  va_end    (errlist);

  if (strcmp (bufftab, WARNSTR) == 0)
    warnnbr ++;
  else {
    fprintf (stderr, "WARNING: %s\n", bufftab);
    fflush  (stderr);
  }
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
  MPI_Comm            proccomm;
  int                 proclocnum;
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Dordering    ordedat;
  SCOTCH_Strat        stradat;
  FILE *              fileptr;
  int                 thrdprolvl;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }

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

  SCOTCH_stratInit (&stradat);
  if (SCOTCH_stratDgraphOrder (&stradat, STRASTR) != 0) {
    SCOTCH_errorPrint ("main: cannot build strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphOrderInit (&grafdat, &ordedat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize ordering");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphOrderCompute (&grafdat, &ordedat, &stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot compute ordering");
    exit (EXIT_FAILURE);
  }

  if (warnnbr == 0) {
    SCOTCH_errorPrint ("main: no warning from vdgraphSeparateMlUncoarsen compiled with SCOTCH_DEBUG_VDGRAPH2, though no coarser graph was separated");
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphOrderExit (&grafdat, &ordedat);
  SCOTCH_stratExit       (&stradat);
  SCOTCH_dgraphExit      (&grafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
