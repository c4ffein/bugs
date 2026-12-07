/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks which separator the parallel separation methods
**  keep when the processes compute several: the one of fewest vertices
**  and, among these, the one of which the two separated parts are
**  closest in load, whichever part is the heavier.
**
**  The "q" method runs a sequential strategy on every process and keeps
**  the best separator. The multilevel method, when it folds with
**  duplication, runs on two copies of the coarser graph and keeps the
**  best of both. Strategy conditions ("rank", "proc", "levl") can give
**  each process, or each copy, a method of its own.
**
**  Three strategies are run from the same initial state (all vertices
**  in part 0) and the same state of the random generator. In the first
**  and the second, only one process, or one copy, computes a separator:
**  the others run "z", which leaves all vertices in part 0, and which
**  the methods never prefer. The third one runs both together: it must
**  keep the best of the first two.
**
**  Usage: test_vdgraph_separate_best graph_file strat_first strat_second strat_both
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

#define TESTABS(x)                  (((x) < 0) ? - (x) : (x))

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
  FILE *              fileptr;
  Gnum                fronnbrtab[3];              /* Number of vertices of each separator                    */
  Gnum                loaddlttab[3];              /* Their load imbalance: load of part 0 minus load of part 1 */
  int                 bestnum;
  int                 stranum;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if (argc != 5) {
    SCOTCH_errorPrint ("usage: %s graph_file strat_first strat_second strat_both", argv[0]);
    exit (EXIT_FAILURE);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_rank (proccomm, &proclocnum);

  if (SCOTCH_dgraphInit (&srcgrafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  fileptr = NULL;                                 /* Centralized graph file is read by the root process */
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

  for (stranum = 0; stranum < 3; stranum ++) {
    Vdgraph             grafdat;
    Strat *             straptr;
    Gnum                compglbsize0;
    Gnum                compglbsize1;

    SCOTCH_randomReset ();                        /* Same random numbers for the three strategies */

    vdgraphInit (&grafdat, proccomm);             /* Build a separator graph with all vertices in part 0 */
    grafdat.s          = *((Dgraph *) CONTEXTGETOBJECT (libgrafptr));
    grafdat.s.flagval &= ~DGRAPHFREEALL;          /* Arrays belong to the source graph */
    grafdat.levlnum    = 0;
    grafdat.contptr    = CONTEXTGETDATA (libgrafptr);
    if (((grafdat.partgsttax = (GraphPart *) memAlloc (grafdat.s.vertgstnbr * sizeof (GraphPart))) == NULL) ||
        ((grafdat.fronloctab = (Gnum *)      memAlloc (grafdat.s.vertlocnbr * sizeof (Gnum)))      == NULL)) {
      SCOTCH_errorPrint ("main: out of memory");
      exit (EXIT_FAILURE);
    }
    grafdat.partgsttax -= grafdat.s.baseval;
    vdgraphZero (&grafdat);

    if ((straptr = stratInit (&vdgraphseparateststratab, argv[2 + stranum])) == NULL) {
      SCOTCH_errorPrint ("main: invalid separation strategy (%d)", stranum);
      exit (EXIT_FAILURE);
    }
    if (vdgraphSeparateSt (&grafdat, straptr) != 0) {
      SCOTCH_errorPrint ("main: cannot separate graph (%d)", stranum);
      exit (EXIT_FAILURE);
    }

    fronnbrtab[stranum] = grafdat.compglbsize[2];
    loaddlttab[stranum] = grafdat.compglbloaddlt;
    compglbsize0        = grafdat.compglbsize[0];
    compglbsize1        = grafdat.compglbsize[1];
    if (proclocnum == 0) {
      printf ("strategy %d: separator of %ld vertices, parts of loads %ld and %ld\n",
              stranum, (long) grafdat.compglbsize[2], (long) grafdat.compglbload[0], (long) grafdat.compglbload[1]);
      fflush (stdout);
    }

    stratExit   (straptr);
    vdgraphExit (&grafdat);

    if ((compglbsize0 == 0) || (compglbsize1 == 0)) { /* Global values: same test on all processes */
      SCOTCH_errorPrint ("main: strategy %d left a part empty", stranum);
      MPI_Finalize ();
      exit ((stranum < 2) ? 77 : EXIT_FAILURE);   /* Nothing to compare the third strategy with */
    }
  }

  bestnum = ((fronnbrtab[1] < fronnbrtab[0]) ||
             ((fronnbrtab[1] == fronnbrtab[0]) && (TESTABS (loaddlttab[1]) < TESTABS (loaddlttab[0])))) ? 1 : 0;
  if ((fronnbrtab[2] != fronnbrtab[bestnum]) ||
      (TESTABS (loaddlttab[2]) != TESTABS (loaddlttab[bestnum]))) {
    SCOTCH_errorPrint ("main: the separator kept has %ld vertices and load imbalance %ld, not the best one computed, of %ld vertices and load imbalance %ld",
                       (long) fronnbrtab[2], (long) loaddlttab[2], (long) fronnbrtab[bestnum], (long) loaddlttab[bestnum]);
    MPI_Finalize ();
    exit (EXIT_FAILURE);
  }

  CONTEXTEXIT (libgrafptr);
  SCOTCH_dgraphExit (&srcgrafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
