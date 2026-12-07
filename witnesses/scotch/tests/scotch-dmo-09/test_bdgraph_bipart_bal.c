/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks the "bal" variable of the distributed bipartitioning
**  strategies, that is, the imbalance ratio of the active graph: the
**  absolute difference of the load of part 0 from its average, divided
**  by this average. Strategy conditions such as "(bal>0.05)?x;" read it.
**
**  A distributed active graph is bipartitioned with bdgraphBipartSt().
**  Afterwards, on every process, the imbalance ratio of the graph must
**  be the one of its part loads. When "gather" is given, the graph is
**  then centralized with bdgraphGatherAll(), as the "q" method does
**  before it runs a sequential strategy, and the imbalance ratio of
**  every centralized copy must be the one of the distributed graph.
**
**  Usage: test_bdgraph_bipart_bal graph_file strategy [gather]
*/

#include <math.h>
#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/context.h"
#include "../libscotch/parser.h"
#include "../libscotch/arch.h"
#include "../libscotch/graph.h"
#include "../libscotch/bgraph.h"
#include "../libscotch/dgraph.h"
#include "../libscotch/dmapping.h"
#include "../libscotch/bdgraph.h"
#include "../libscotch/bdgraph_bipart_st.h"

#include "ptscotch.h"

#define TESTBALEPSILON              1e-9

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 procglbnbr;
  int                 proclocnum;
  SCOTCH_Dgraph       orggrafdat;
  SCOTCH_Arch         archdat;
  ArchDom             domnorg;
  ArchDom             domnsubtab[2];
  Bdgraph             actgrafdat;
  Bgraph              cengrafdat;
  Context             contdat;
  Strat *             straptr;
  FILE *              fileptr;
  int                 gathval;                    /* Whether the centralized graph is checked */
  double              bbalglbval;                 /* Imbalance ratio, from the part loads     */
  int                 cheklocval;
  int                 chekglbval;
#ifdef SCOTCH_PTHREAD
  int                 thrdreqlvl;
  int                 thrdprolvl;
#endif /* SCOTCH_PTHREAD */

  SCOTCH_errorProg (argv[0]);

#ifdef SCOTCH_PTHREAD
  thrdreqlvl = MPI_THREAD_MULTIPLE;
  if (MPI_Init_thread (&argc, &argv, thrdreqlvl, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize (1)");
    exit (EXIT_FAILURE);
  }
#else /* SCOTCH_PTHREAD */
  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize (2)");
    exit (EXIT_FAILURE);
  }
#endif /* SCOTCH_PTHREAD */

  if (((argc != 3) && (argc != 4)) ||
      ((argc == 4) && (strcmp (argv[3], "gather") != 0))) {
    SCOTCH_errorPrint ("usage: %s graph_file strategy [gather]", argv[0]);
    exit (EXIT_FAILURE);
  }
  gathval = (argc == 4);

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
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

  if (bdgraphInit (&actgrafdat, (Dgraph *) &orggrafdat, NULL, (Arch *) &archdat, domnsubtab) != 0) { /* All vertices in part 0 */
    SCOTCH_errorPrint ("main: cannot initialize active graph");
    exit (EXIT_FAILURE);
  }
  actgrafdat.contptr = &contdat;

  if ((straptr = stratInit (&bdgraphbipartststratab, argv[2])) == NULL) {
    SCOTCH_errorPrint ("main: invalid bipartitioning strategy");
    exit (EXIT_FAILURE);
  }

  if (bdgraphBipartSt (&actgrafdat, straptr) != 0) {
    SCOTCH_errorPrint ("main: cannot bipartition graph");
    exit (EXIT_FAILURE);
  }

  if (actgrafdat.compglbload0avg == 0) {
    SCOTCH_errorPrint ("main: invalid average load");
    exit (EXIT_FAILURE);
  }
  bbalglbval = fabs ((double) actgrafdat.compglbload0dlt) / (double) actgrafdat.compglbload0avg;

  cheklocval = 0;
  if (gathval == 0) {
    if (fabs (actgrafdat.bbalglbval - bbalglbval) > TESTBALEPSILON) {
      SCOTCH_errorPrint ("main: imbalance ratio is %g, while load of part 0 is %ld, away by %ld from average %ld, that is, a ratio of %g",
                         actgrafdat.bbalglbval, (long) actgrafdat.compglbload0, (long) actgrafdat.compglbload0dlt,
                         (long) actgrafdat.compglbload0avg, bbalglbval);
      cheklocval = 1;
    }
  }
  else {
    Gnum *              vnumloctax;

    vnumloctax = actgrafdat.s.vnumloctax;         /* As bdgraphBipartSq() does */
    actgrafdat.s.vnumloctax = NULL;
    cengrafdat.bbalval = -1.0;                    /* Not an imbalance ratio */
    if (bdgraphGatherAll (&actgrafdat, &cengrafdat) != 0) {
      SCOTCH_errorPrint ("main: cannot build centralized graph");
      exit (EXIT_FAILURE);
    }
    actgrafdat.s.vnumloctax = vnumloctax;

    if (fabs (cengrafdat.bbalval - bbalglbval) > TESTBALEPSILON) {
      SCOTCH_errorPrint ("main: imbalance ratio of centralized graph is %g, while load of part 0 is %ld, away by %ld from average %ld, that is, a ratio of %g",
                         cengrafdat.bbalval, (long) cengrafdat.compload0, (long) cengrafdat.compload0dlt,
                         (long) cengrafdat.compload0avg, bbalglbval);
      cheklocval = 1;
    }
    bgraphExit (&cengrafdat);
  }

  if (MPI_Allreduce (&cheklocval, &chekglbval, 1, MPI_INT, MPI_MAX, proccomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }
  if (chekglbval != 0) {                          /* Messages already printed by the processes concerned */
    MPI_Finalize ();
    exit (EXIT_FAILURE);
  }

  stratExit          (straptr);
  bdgraphExit        (&actgrafdat);
  SCOTCH_archExit    (&archdat);
  SCOTCH_dgraphExit  (&orggrafdat);
  contextExit        (&contdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
