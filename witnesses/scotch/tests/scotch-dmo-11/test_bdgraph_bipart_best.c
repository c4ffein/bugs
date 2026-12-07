/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks which bipartition the parallel bipartitioning
**  methods keep when the processes compute several: the one of
**  smallest communication load and, among these, the one closest to
**  balance, whichever part is the heavier.
**
**  The "q" method runs a sequential strategy on every process and keeps
**  the best bipartition. The multilevel method, when it folds with
**  duplication, runs on two copies of the coarser graph and keeps the
**  best of both. Strategy conditions ("rank", "proc", "levl") can give
**  each process, or each copy, a method of its own.
**
**  Three strategies are run from the same initial state (all vertices
**  in part 0) and the same state of the random generator. In the first
**  and the second, only one process, or one copy, computes a
**  bipartition: the others run "z", which leaves all vertices in part
**  0, and which the methods never prefer. The third one runs both
**  together: it must keep the best of the first two.
**
**  Usage: test_bdgraph_bipart_best graph_file strat_first strat_second strat_both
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
#include "../libscotch/arch.h"
#include "../libscotch/dgraph.h"
#include "../libscotch/dmapping.h"
#include "../libscotch/bdgraph.h"
#include "../libscotch/bdgraph_bipart_st.h"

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
  SCOTCH_Dgraph       orggrafdat;
  SCOTCH_Arch         archdat;
  ArchDom             domnorg;
  ArchDom             domnsubtab[2];
  Context             contdat;
  FILE *              fileptr;
  Gnum                commloadtab[3];             /* Communication load of each bipartition          */
  Gnum                loaddlttab[3];              /* Their load imbalance: load of part 0 to average */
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

  if (SCOTCH_dgraphInit (&orggrafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  fileptr = NULL;                                 /* Centralized graph file is read by the root process */
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[1], "r")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open graph file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphLoad (&orggrafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  if (fileptr != NULL)
    fclose (fileptr);
  if (SCOTCH_dgraphGhst (&orggrafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot compute ghost edge array");
    exit (EXIT_FAILURE);
  }

  contextInit        (&contdat);
  contextOptionsInit (&contdat);
  if (contextCommit (&contdat) != 0) {
    SCOTCH_errorPrint ("main: cannot commit context");
    exit (EXIT_FAILURE);
  }

  SCOTCH_archInit  (&archdat);                    /* Two subdomains of same weight */
  SCOTCH_archCmplt (&archdat, 2);
  archDomFrst ((Arch *) &archdat, &domnorg);
  if (archDomBipart ((Arch *) &archdat, &domnorg, &domnsubtab[0], &domnsubtab[1]) != 0) {
    SCOTCH_errorPrint ("main: cannot bipartition domain");
    exit (EXIT_FAILURE);
  }

  for (stranum = 0; stranum < 3; stranum ++) {
    Bdgraph             actgrafdat;
    Strat *             straptr;
    Gnum                compglbsize0;

    SCOTCH_randomReset ();                        /* Same random numbers for the three strategies */

    if (bdgraphInit (&actgrafdat, (Dgraph *) &orggrafdat, NULL, (Arch *) &archdat, domnsubtab) != 0) { /* All vertices in part 0 */
      SCOTCH_errorPrint ("main: cannot initialize active graph");
      exit (EXIT_FAILURE);
    }
    actgrafdat.contptr = &contdat;

    if ((straptr = stratInit (&bdgraphbipartststratab, argv[2 + stranum])) == NULL) {
      SCOTCH_errorPrint ("main: invalid bipartitioning strategy (%d)", stranum);
      exit (EXIT_FAILURE);
    }
    if (bdgraphBipartSt (&actgrafdat, straptr) != 0) {
      SCOTCH_errorPrint ("main: cannot bipartition graph (%d)", stranum);
      exit (EXIT_FAILURE);
    }

    commloadtab[stranum] = actgrafdat.commglbload;
    loaddlttab[stranum]  = actgrafdat.compglbload0dlt;
    compglbsize0         = actgrafdat.compglbsize0;
    if (proclocnum == 0) {
      printf ("strategy %d: communication load %ld, load of part 0 %ld for an average of %ld\n",
              stranum, (long) actgrafdat.commglbload, (long) actgrafdat.compglbload0, (long) actgrafdat.compglbload0avg);
      fflush (stdout);
    }

    stratExit   (straptr);
    bdgraphExit (&actgrafdat);

    if ((compglbsize0 == 0) || (compglbsize0 == ((Dgraph *) &orggrafdat)->vertglbnbr)) { /* Global values: same test on all processes */
      SCOTCH_errorPrint ("main: strategy %d left a part empty", stranum);
      MPI_Finalize ();
      exit ((stranum < 2) ? 77 : EXIT_FAILURE);   /* Nothing to compare the third strategy with */
    }
  }

  bestnum = ((commloadtab[1] < commloadtab[0]) ||
             ((commloadtab[1] == commloadtab[0]) && (TESTABS (loaddlttab[1]) < TESTABS (loaddlttab[0])))) ? 1 : 0;
  if ((commloadtab[2] != commloadtab[bestnum]) ||
      (TESTABS (loaddlttab[2]) != TESTABS (loaddlttab[bestnum]))) {
    SCOTCH_errorPrint ("main: the bipartition kept has communication load %ld and load imbalance %ld, not the best one computed, of communication load %ld and load imbalance %ld",
                       (long) commloadtab[2], (long) loaddlttab[2], (long) commloadtab[bestnum], (long) loaddlttab[bestnum]);
    MPI_Finalize ();
    exit (EXIT_FAILURE);
  }

  SCOTCH_archExit   (&archdat);
  SCOTCH_dgraphExit (&orggrafdat);
  contextExit       (&contdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
