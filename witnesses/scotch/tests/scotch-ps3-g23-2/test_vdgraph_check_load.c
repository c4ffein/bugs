/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks that vdgraphCheck() reports a wrong part load as
**  a load error.  It builds a consistent distributed separator graph,
**  makes its local part loads wrong while its part sizes stay right,
**  and reads the message that vdgraphCheck() prints when it rejects
**  the graph: the message must speak of loads, not of sizes.
**
**  The error routine of the library is replaced by the one below,
**  which keeps the last message.
*/

#include <mpi.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef SCOTCH_PTSCOTCH
#define SCOTCH_PTSCOTCH
#endif /* SCOTCH_PTSCOTCH */

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/dgraph.h"
#include "../libscotch/vdgraph.h"

#include "ptscotch.h"

static char                 errotab[256] = "";    /* Last error message printed */

/* This routine replaces the error routine of
** the libptscotcherr library. It prints the
** message and keeps it.
** It returns:
** - void  : in all cases.
*/

void
SCOTCH_errorPrint (
const char * const          errstr,
...)
{
  char                bufftab[256];
  va_list             errlist;

  va_start  (errlist, errstr);
  vsnprintf (bufftab, sizeof (bufftab), errstr, errlist);
  va_end    (errlist);

  strcpy  (errotab, bufftab);
  fprintf (stderr, "ERROR: %s\n", bufftab);
  fflush  (stderr);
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
  SCOTCH_Dgraph       srcgrafdat;                 /* Source graph, as the library builds it */
  Vdgraph             grafdat;                    /* Separator graph to check               */
  char                messtab[256];
  FILE *              fileptr;
  int                 thrdprolvl;

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s loadsum|partload graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_rank (proccomm, &proclocnum);

  if (SCOTCH_dgraphInit (&srcgrafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  fileptr = NULL;
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[2], "r")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open graph file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphLoad (&srcgrafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  if (fileptr != NULL)
    fclose (fileptr);
  if (SCOTCH_dgraphGhst (&srcgrafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot compute ghost edge array");
    exit (EXIT_FAILURE);
  }

  vdgraphInit (&grafdat, proccomm);               /* Build a separator graph with all vertices in part 0 */
  grafdat.s          = *((Dgraph *) (void *) &srcgrafdat); /* A graph without context is the graph itself */
  grafdat.s.flagval &= ~DGRAPHFREEALL;            /* Arrays belong to the source graph                   */
  grafdat.levlnum    = 0;
  if (((grafdat.partgsttax = (GraphPart *) memAlloc (grafdat.s.vertgstnbr * sizeof (GraphPart))) == NULL) ||
      ((grafdat.fronloctab = (Gnum *)      memAlloc (grafdat.s.vertlocnbr * sizeof (Gnum)))      == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  grafdat.partgsttax -= grafdat.s.baseval;
  vdgraphZero (&grafdat);

  if (vdgraphCheck (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: consistent separator graph rejected");
    exit (EXIT_FAILURE);
  }

  if (strcmp (argv[1], "loadsum") == 0)           /* Local loads no longer sum to the local load of the graph */
    grafdat.complocload[0] ++;
  else if (strcmp (argv[1], "partload") == 0) {   /* Sum is kept, for the sum test to pass */
    grafdat.complocload[0] --;
    grafdat.complocload[1] ++;
  }
  else {
    SCOTCH_errorPrint ("main: invalid test name");
    exit (EXIT_FAILURE);
  }

  errotab[0] = '\0';
  if (vdgraphCheck (&grafdat) == 0) {
    SCOTCH_errorPrint ("main: inconsistent separator graph accepted");
    exit (EXIT_FAILURE);
  }
  strcpy (messtab, errotab);
  if ((strstr (messtab, "load") == NULL) ||
      (strstr (messtab, "size") != NULL)) {
    SCOTCH_errorPrint ("main: vdgraphCheck reported wrong local loads as \"%s\"", messtab);
    exit (EXIT_FAILURE);
  }

  vdgraphExit (&grafdat);
  SCOTCH_dgraphExit (&srcgrafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
