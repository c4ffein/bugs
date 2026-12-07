/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks that a separator of a distributed graph which is
**  saved with vdgraphStoreSave () and brought back with
**  vdgraphStoreUpdt () comes back whole: the parts of the vertices, and
**  the global and local loads and sizes of the three parts.
**
**  It does what vdgraphSeparateSt () does to choose between two
**  strategies: it saves the initial state of the graph (all vertices in
**  part 0), computes a separator, saves it, brings the initial state
**  back, then the separator, and compares each restored state with a
**  copy that it took when saving.
**
**  Usage: mpirun -np 2 test_vdgraph_store graph_file
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef SCOTCH_PTSCOTCH
#define SCOTCH_PTSCOTCH
#endif /* SCOTCH_PTSCOTCH */

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/context.h"
#include "../libscotch/parser.h"
#include "../libscotch/dgraph.h"
#include "../libscotch/vdgraph.h"
#include "../libscotch/vdgraph_separate_st.h"

#include "ptscotch.h"

/* A copy of the state of a separator graph. */

typedef struct TestState_ {
  Gnum                      compglbload[3];
  Gnum                      compglbsize[3];
  Gnum                      complocload[3];
  Gnum                      complocsize[3];
  GraphPart *               partloctab;           /* Parts of the local vertices */
} TestState;

/* This routine copies the state of
** the given separator graph.
*/

static
void
testStateSave (
const Vdgraph * const       grafptr,
TestState * const           statptr)
{
  if ((statptr->partloctab = (GraphPart *) memAlloc (grafptr->s.vertlocnbr * sizeof (GraphPart))) == NULL) {
    SCOTCH_errorPrint ("testStateSave: out of memory");
    exit (EXIT_FAILURE);
  }
  memCpy (statptr->compglbload, grafptr->compglbload, 3 * sizeof (Gnum));
  memCpy (statptr->compglbsize, grafptr->compglbsize, 3 * sizeof (Gnum));
  memCpy (statptr->complocload, grafptr->complocload, 3 * sizeof (Gnum));
  memCpy (statptr->complocsize, grafptr->complocsize, 3 * sizeof (Gnum));
  memCpy (statptr->partloctab, grafptr->partgsttax + grafptr->s.baseval, grafptr->s.vertlocnbr * sizeof (GraphPart));
}

/* This routine compares the state of the given
** separator graph with the given copy, on all
** processes.
** It returns:
** - 0   : if the state is the same on all processes.
** - !0  : if it differs on some process.
*/

static
int
testStateCheck (
const Vdgraph * const       grafptr,
const TestState * const     statptr,
const char * const          nameptr)
{
  int                 cheklocval;
  int                 chekglbval;

  cheklocval = 0;
  if ((memcmp (statptr->compglbload, grafptr->compglbload, 3 * sizeof (Gnum)) != 0) ||
      (memcmp (statptr->compglbsize, grafptr->compglbsize, 3 * sizeof (Gnum)) != 0)) {
    SCOTCH_errorPrint ("main: %s restored with other global part loads or sizes than saved", nameptr);
    cheklocval = 1;
  }
  if (memcmp (statptr->partloctab, grafptr->partgsttax + grafptr->s.baseval, grafptr->s.vertlocnbr * sizeof (GraphPart)) != 0) {
    SCOTCH_errorPrint ("main: %s restored with other vertex parts than saved", nameptr);
    cheklocval = 1;
  }
  if (memcmp (statptr->complocsize, grafptr->complocsize, 3 * sizeof (Gnum)) != 0) {
    SCOTCH_errorPrint ("main: %s restored with local part sizes (%ld,%ld,%ld), saved with (%ld,%ld,%ld)", nameptr,
                       (long) grafptr->complocsize[0], (long) grafptr->complocsize[1], (long) grafptr->complocsize[2],
                       (long) statptr->complocsize[0], (long) statptr->complocsize[1], (long) statptr->complocsize[2]);
    cheklocval = 1;
  }
  if (memcmp (statptr->complocload, grafptr->complocload, 3 * sizeof (Gnum)) != 0) {
    SCOTCH_errorPrint ("main: %s restored with local part loads (%ld,%ld,%ld), saved with (%ld,%ld,%ld)", nameptr,
                       (long) grafptr->complocload[0], (long) grafptr->complocload[1], (long) grafptr->complocload[2],
                       (long) statptr->complocload[0], (long) statptr->complocload[1], (long) statptr->complocload[2]);
    cheklocval = 1;
  }

  if (MPI_Allreduce (&cheklocval, &chekglbval, 1, MPI_INT, MPI_MAX, grafptr->s.proccomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }

  return (chekglbval);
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
  int                 thrdprolvl;
  SCOTCH_Dgraph       srcgrafdat;                 /* Source graph, as the library builds it */
  SCOTCH_Dgraph *     libgrafptr;
  CONTEXTDECL        (libgrafptr);
  Vdgraph             grafdat;                    /* Separator graph                        */
  VdgraphStore        stortab[2];                 /* Saved separator, and saved initial state */
  TestState           stattab[2];                 /* Their copies                             */
  Strat *             straptr;
  FILE *              fileptr;
  int                 o;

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

  if (SCOTCH_dgraphInit (&srcgrafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  fileptr = NULL;
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[1], "r")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open graph file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphLoad (&srcgrafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  if (fileptr != NULL)
    fclose (fileptr);

  libgrafptr = &srcgrafdat;
  if (CONTEXTINIT (libgrafptr)) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }
  if (dgraphGhst ((Dgraph *) CONTEXTGETOBJECT (libgrafptr)) != 0) {
    SCOTCH_errorPrint ("main: cannot compute ghost edge array");
    exit (EXIT_FAILURE);
  }

  vdgraphInit (&grafdat, proccomm);               /* Build a separator graph with all vertices in part 0 */
  grafdat.s          = *((Dgraph *) CONTEXTGETOBJECT (libgrafptr));
  grafdat.s.flagval &= ~DGRAPHFREEALL;            /* Arrays belong to the source graph */
  grafdat.levlnum    = 0;
  grafdat.contptr    = CONTEXTGETDATA (libgrafptr);
  if (((grafdat.partgsttax = (GraphPart *) memAlloc (grafdat.s.vertgstnbr * sizeof (GraphPart))) == NULL) ||
      ((grafdat.fronloctab = (Gnum *)      memAlloc (grafdat.s.vertlocnbr * sizeof (Gnum)))      == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  grafdat.partgsttax -= grafdat.s.baseval;
  vdgraphZero (&grafdat);

  if ((vdgraphStoreInit (&grafdat, &stortab[0]) != 0) ||
      (vdgraphStoreInit (&grafdat, &stortab[1]) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize save structures");
    exit (EXIT_FAILURE);
  }

  testStateSave    (&grafdat, &stattab[1]);       /* Save initial state */
  vdgraphStoreSave (&grafdat, &stortab[1]);

  if ((straptr = stratInit (&vdgraphseparateststratab, "q{strat=h}")) == NULL) { /* Compute a separator: all the graph on one process, graph growing */
    SCOTCH_errorPrint ("main: cannot build separation strategy");
    exit (EXIT_FAILURE);
  }
  o = vdgraphSeparateSt (&grafdat, straptr);
  stratExit (straptr);
  if (o != 0) {
    SCOTCH_errorPrint ("main: cannot separate graph");
    exit (EXIT_FAILURE);
  }
  if ((grafdat.compglbsize[0] == 0) || (grafdat.compglbsize[1] == 0) || (grafdat.compglbsize[2] == 0)) {
    SCOTCH_errorPrint ("main: no separator computed");
    MPI_Finalize ();
    exit (77);                                    /* Nothing to tell from the initial state */
  }

  testStateSave    (&grafdat, &stattab[0]);       /* Save separator */
  vdgraphStoreSave (&grafdat, &stortab[0]);

  vdgraphStoreUpdt (&grafdat, &stortab[1]);       /* Bring initial state back, then separator */
  o  = testStateCheck (&grafdat, &stattab[1], "initial state");
  vdgraphStoreUpdt (&grafdat, &stortab[0]);
  o |= testStateCheck (&grafdat, &stattab[0], "separator");
  if (o != 0) {
    MPI_Finalize ();
    exit (EXIT_FAILURE);
  }

  vdgraphStoreExit (&stortab[0]);
  vdgraphStoreExit (&stortab[1]);
  memFree (stattab[0].partloctab);
  memFree (stattab[1].partloctab);
  vdgraphExit (&grafdat);
  CONTEXTEXIT (libgrafptr);
  SCOTCH_dgraphExit (&srcgrafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
