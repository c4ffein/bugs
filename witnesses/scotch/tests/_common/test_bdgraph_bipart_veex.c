/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks the handling of external gains by the distributed
**  bipartitioning methods. The external gain of a vertex is what the
**  communication load changes by when the vertex goes from part 0 to
**  part 1, because of its neighbors outside of the active graph.
**  bdgraphInit() does not compute external gains yet; the test attaches
**  an external gain array to the active graph, which is what the code
**  of the methods provides for.
**
**  A first strategy, possibly empty, is applied to an active graph
**  without external gains. Deterministic external gains are then
**  attached, with the communication load and the external gain of the
**  current bipartition. Then, either:
**  - "bipart": a second strategy is applied, after which the graph must
**    be consistent: bdgraphCheck() recomputes the communication load
**    and the external gain from the part and external gain arrays;
**  - "gather": the graph is centralized with bdgraphGatherAll(), as the
**    "q" method does, and every process must hold the external gain of
**    every vertex.
**
**  Gains are either "mixed" (values from -5 to 5, depending on the
**  global number of the vertex) or "uniform" (3 for every vertex; the
**  array then spans the whole graph on every process, so that it holds
**  the gain of a vertex at its global number as well).
**
**  Usage: test_bdgraph_bipart_veex bipart|gather graph_file mixed|uniform
**           first_strategy [second_strategy]
*/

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

#define TESTVEEXUNIFORM             3

/* External gain of a vertex, from its global number, counted from 0. */

static
Gnum
testVeexVal (
const int                   unifval,              /* Whether gains are uniform        */
const Gnum                  vertglbidx)           /* Global vertex number, without base */
{
  return ((unifval != 0) ? TESTVEEXUNIFORM : (((vertglbidx * 7919) % 11) - 5));
}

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
  Context             contdat;
  Strat *             straptr;
  FILE *              fileptr;
  int                 gathval;                    /* Whether the centralized graph is checked */
  int                 unifval;                    /* Whether external gains are uniform       */
  Gnum *              veexloctab;
  Gnum                veexlocnbr;
  Gnum                vertglbadj;                 /* Un-based global number of first local vertex */
  Gnum                vertlocnum;
  Gnum                reduloctab[3];
  Gnum                reduglbtab[3];
  int                 cheklocval;
  int                 chekglbval;
  int                 o;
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

  if (((argc != 5) && (argc != 6)) ||
      ((strcmp (argv[1], "bipart") != 0) && (strcmp (argv[1], "gather")  != 0)) ||
      ((strcmp (argv[3], "mixed")  != 0) && (strcmp (argv[3], "uniform") != 0)) ||
      ((strcmp (argv[1], "bipart") == 0) && (argc != 6))) {
    SCOTCH_errorPrint ("usage: %s bipart|gather graph_file mixed|uniform first_strategy [second_strategy]", argv[0]);
    exit (EXIT_FAILURE);
  }
  gathval = (strcmp (argv[1], "gather")  == 0);
  unifval = (strcmp (argv[3], "uniform") == 0);

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  if (SCOTCH_dgraphInit (&orggrafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  fileptr = NULL;                                 /* Centralized graph file is read by the root process */
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[2], "r")) == NULL)) {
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

  if (bdgraphInit (&actgrafdat, (Dgraph *) &orggrafdat, NULL, (Arch *) &archdat, domnsubtab) != 0) { /* All vertices in part 0, no part array yet */
    SCOTCH_errorPrint ("main: cannot initialize active graph");
    exit (EXIT_FAILURE);
  }
  actgrafdat.contptr = &contdat;

  if ((straptr = stratInit (&bdgraphbipartststratab, argv[4])) == NULL) {
    SCOTCH_errorPrint ("main: invalid first bipartitioning strategy");
    exit (EXIT_FAILURE);
  }
  if (bdgraphBipartSt (&actgrafdat, straptr) != 0) { /* Bipartition without external gains */
    SCOTCH_errorPrint ("main: cannot bipartition graph (1)");
    exit (EXIT_FAILURE);
  }
  stratExit (straptr);

  veexlocnbr = (unifval != 0) ? actgrafdat.s.vertglbnbr : actgrafdat.s.vertlocnbr;
  if ((veexloctab = (Gnum *) memAlloc ((veexlocnbr + 1) * sizeof (Gnum))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  vertglbadj = actgrafdat.s.procvrttab[proclocnum] - actgrafdat.s.baseval;
  for (vertlocnum = 0; vertlocnum < veexlocnbr; vertlocnum ++)
    veexloctab[vertlocnum] = testVeexVal (unifval, vertglbadj + vertlocnum);

  reduloctab[0] =                                 /* Sum of external gains                     */
  reduloctab[1] =                                 /* External load of current bipartition      */
  reduloctab[2] = 0;                              /* External gain if all vertices swap parts  */
  for (vertlocnum = 0; vertlocnum < actgrafdat.s.vertlocnbr; vertlocnum ++) {
    Gnum                partval;

    partval = (actgrafdat.partgsttax != NULL) ? (Gnum) actgrafdat.partgsttax[vertlocnum + actgrafdat.s.baseval] : 0;
    reduloctab[0] += veexloctab[vertlocnum];
    reduloctab[1] += veexloctab[vertlocnum] * partval;
    reduloctab[2] += veexloctab[vertlocnum] * (1 - 2 * partval);
  }
  if (MPI_Allreduce (reduloctab, reduglbtab, 3, GNUM_MPI, MPI_SUM, proccomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: communication error (1)");
    exit (EXIT_FAILURE);
  }
  actgrafdat.veexloctax       = veexloctab - actgrafdat.s.baseval; /* Array will be freed by bdgraphExit() */
  actgrafdat.veexglbsum       = reduglbtab[0];
  actgrafdat.commglbloadextn0 = 0;                /* No external load when all vertices are in part 0 */
  actgrafdat.commglbgainextn0 = reduglbtab[0];
  actgrafdat.commglbload     += reduglbtab[1];
  actgrafdat.commglbgainextn  = reduglbtab[2];
  if (bdgraphCheck (&actgrafdat) != 0) {          /* The starting point must be sound */
    SCOTCH_errorPrint ("main: cannot attach external gains");
    MPI_Finalize ();
    exit (77);
  }

  cheklocval = 0;
  if (gathval != 0) {
    Bgraph              cengrafdat;
    Gnum *              vnumloctax;
    Gnum                vertnum;
    Gnum                vertnbr;                  /* Number of vertices of which external gain is wrong */

    vnumloctax = actgrafdat.s.vnumloctax;         /* As bdgraphBipartSq() does */
    actgrafdat.s.vnumloctax = NULL;
    if (bdgraphGatherAll (&actgrafdat, &cengrafdat) != 0) {
      SCOTCH_errorPrint ("main: cannot build centralized graph");
      exit (EXIT_FAILURE);
    }
    actgrafdat.s.vnumloctax = vnumloctax;

    if (cengrafdat.veextax == NULL) {
      SCOTCH_errorPrint ("main: centralized graph has no external gain array");
      cheklocval = 1;
    }
    else {
      for (vertnum = cengrafdat.s.vertnnd - 1, vertnbr = 0; vertnum >= cengrafdat.s.baseval; vertnum --) {
        if (cengrafdat.veextax[vertnum] != testVeexVal (unifval, vertnum - cengrafdat.s.baseval)) {
          vertnbr ++;
          o = (int) (vertnum - cengrafdat.s.baseval); /* Keep first one */
        }
      }
      if (vertnbr != 0) {
        SCOTCH_errorPrint ("main: %ld of the %ld external gains of the centralized graph are wrong; the first is the one of vertex %d, %ld instead of %ld",
                           (long) vertnbr, (long) cengrafdat.s.vertnbr, o,
                           (long) cengrafdat.veextax[o + cengrafdat.s.baseval], (long) testVeexVal (unifval, o));
        cheklocval = 1;
      }
    }
    bgraphExit (&cengrafdat);
  }
  else {
    if ((straptr = stratInit (&bdgraphbipartststratab, argv[5])) == NULL) {
      SCOTCH_errorPrint ("main: invalid second bipartitioning strategy");
      exit (EXIT_FAILURE);
    }
    o = bdgraphBipartSt (&actgrafdat, straptr);   /* Bipartition with external gains */
    if (MPI_Allreduce (&o, &chekglbval, 1, MPI_INT, MPI_MAX, proccomm) != MPI_SUCCESS) {
      SCOTCH_errorPrint ("main: communication error (2)");
      exit (EXIT_FAILURE);
    }
    if (chekglbval != 0) {
      SCOTCH_errorPrint ("main: cannot bipartition graph (2)");
      exit (EXIT_FAILURE);
    }
    stratExit (straptr);

    if (bdgraphCheck (&actgrafdat) != 0) {        /* Same result on every process */
      SCOTCH_errorPrint ("main: communication load %ld or external gain %ld of bipartition is not the one of its part array",
                         (long) actgrafdat.commglbload, (long) actgrafdat.commglbgainextn);
      cheklocval = 1;
    }
  }

  if (MPI_Allreduce (&cheklocval, &chekglbval, 1, MPI_INT, MPI_MAX, proccomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: communication error (3)");
    exit (EXIT_FAILURE);
  }
  if (chekglbval != 0) {                          /* Messages already printed by the processes concerned */
    MPI_Finalize ();
    exit (EXIT_FAILURE);
  }

  bdgraphExit        (&actgrafdat);
  SCOTCH_archExit    (&archdat);
  SCOTCH_dgraphExit  (&orggrafdat);
  contextExit        (&contdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
