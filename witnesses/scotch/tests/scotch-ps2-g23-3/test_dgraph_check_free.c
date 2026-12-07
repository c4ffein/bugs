/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks that vdgraphCheck() and bdgraphCheck() free their
**  work arrays when they reject a graph the processes do not agree
**  on.  It builds a distributed separator graph (or a distributed
**  bipartition graph) which is consistent on each process, gives it a
**  level number that differs from one process to the next, and
**  checks that the routine returns an error and leaves no memory
**  block of its own allocated.
**
**  Memory blocks are counted by the preloaded alloccount library.
**  The test is skipped when the library is not there or does not see
**  the allocations of libscotch.
*/

#define _GNU_SOURCE
#include <dlfcn.h>
#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef SCOTCH_PTSCOTCH
#define SCOTCH_PTSCOTCH
#endif /* SCOTCH_PTSCOTCH */

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/arch.h"
#include "../libscotch/dgraph.h"
#include "../libscotch/bdgraph.h"
#include "../libscotch/vdgraph.h"

#include "ptscotch.h"

#define EXIT_SKIP                   77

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
  Dgraph *            srcgrafptr;
  volatile long *     armdptr;                    /* Switch of the allocation counter       */
  long             (* livefuncptr) (void);        /* Number of blocks allocated and kept    */
  long                livenbr;
  byte *              dataptr;
  void *              dummptr;
  FILE *              fileptr;
  int                 thrdprolvl;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s vdgraph|bdgraph graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_rank (proccomm, &proclocnum);

  armdptr     = (volatile long *) dlsym (RTLD_DEFAULT, "alloccount_armed");
  livefuncptr = (long (*) (void)) dlsym (RTLD_DEFAULT, "alloccount_live");
  if ((armdptr == NULL) || (livefuncptr == NULL)) {
    SCOTCH_errorPrint ("main: allocation counter not preloaded");
    exit (EXIT_SKIP);
  }
  *armdptr = 1;                                   /* Check that the counter sees the blocks of libscotch */
  dataptr  = (byte *) memAllocGroup (&dummptr, (size_t) 64, NULL);
  livenbr  = livefuncptr ();
  if (dataptr != NULL)
    memFree (dataptr);
  if ((livenbr != 1) || (livefuncptr () != 0)) {
    SCOTCH_errorPrint ("main: allocation counter does not work");
    exit (EXIT_SKIP);
  }
  *armdptr = 0;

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
  if (SCOTCH_dgraphGhst (&srcgrafdat) != 0) {     /* Ghost edge array is not to be built by the check routines */
    SCOTCH_errorPrint ("main: cannot compute ghost edge array");
    exit (EXIT_FAILURE);
  }
  srcgrafptr = (Dgraph *) (void *) &srcgrafdat;   /* A graph without context is the graph itself */

  if (strcmp (argv[1], "vdgraph") == 0) {
    Vdgraph             grafdat;

    vdgraphInit (&grafdat, proccomm);             /* Build a separator graph with all vertices in part 0 */
    grafdat.s          = *srcgrafptr;
    grafdat.s.flagval &= ~DGRAPHFREEALL;          /* Arrays belong to the source graph */
    if (((grafdat.partgsttax = (GraphPart *) memAlloc (grafdat.s.vertgstnbr * sizeof (GraphPart))) == NULL) ||
        ((grafdat.fronloctab = (Gnum *)      memAlloc (grafdat.s.vertlocnbr * sizeof (Gnum)))      == NULL)) {
      SCOTCH_errorPrint ("main: out of memory");
      exit (EXIT_FAILURE);
    }
    grafdat.partgsttax -= grafdat.s.baseval;
    vdgraphZero (&grafdat);

    grafdat.levlnum = 0;
    *armdptr = 1;
    o        = vdgraphCheck (&grafdat);
    *armdptr = 0;
    if (o != 0) {
      SCOTCH_errorPrint ("main: consistent separator graph rejected");
      exit (EXIT_FAILURE);
    }
    if ((livenbr = livefuncptr ()) != 0) {
      SCOTCH_errorPrint ("main: vdgraphCheck left %ld memory blocks allocated after it accepted a graph", livenbr);
      exit (EXIT_FAILURE);
    }

    grafdat.levlnum = (Gnum) proclocnum;          /* Processes no longer agree on global data */
    *armdptr = 1;
    o        = vdgraphCheck (&grafdat);
    *armdptr = 0;
    if (o == 0) {
      SCOTCH_errorPrint ("main: inconsistent separator graph accepted");
      exit (EXIT_FAILURE);
    }
    if ((livenbr = livefuncptr ()) != 0) {
      SCOTCH_errorPrint ("main: vdgraphCheck left %ld memory block(s) allocated after it rejected a graph", livenbr);
      exit (EXIT_FAILURE);
    }

    vdgraphExit (&grafdat);
  }
  else if (strcmp (argv[1], "bdgraph") == 0) {
    Bdgraph             grafdat;

    memSet (&grafdat, 0, sizeof (Bdgraph));       /* Build a bipartition graph with all vertices in part 0, */
    grafdat.s          = *srcgrafptr;             /* with no part array and no edge to the outside          */
    grafdat.s.flagval &= ~DGRAPHFREEALL;
    grafdat.compglbload0max = grafdat.s.veloglbsum;
    grafdat.compglbload0avg =
    grafdat.compglbload0    = grafdat.s.veloglbsum;
    grafdat.complocload0    = grafdat.s.velolocsum;
    grafdat.compglbsize0    = grafdat.s.vertglbnbr;
    grafdat.complocsize0    = grafdat.s.vertlocnbr;
    grafdat.domnwght[0]     =
    grafdat.domnwght[1]     = 1;

    grafdat.levlnum = (INT) proclocnum;           /* Processes do not agree on global data */
    *armdptr = 1;
    o        = bdgraphCheck (&grafdat);
    *armdptr = 0;
    if (o == 0) {
      SCOTCH_errorPrint ("main: inconsistent bipartition graph accepted");
      exit (EXIT_FAILURE);
    }
    if ((livenbr = livefuncptr ()) != 0) {
      SCOTCH_errorPrint ("main: bdgraphCheck left %ld memory block(s) allocated after it rejected a graph", livenbr);
      exit (EXIT_FAILURE);
    }
  }
  else {
    SCOTCH_errorPrint ("main: invalid test name");
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphExit (&srcgrafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
