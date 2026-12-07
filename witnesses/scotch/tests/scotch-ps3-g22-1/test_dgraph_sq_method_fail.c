/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test runs the "q" method of distributed bipartitioning,
**  bdgraphBipartSq(), or its twin for distributed vertex separation,
**  vdgraphSeparateSq(), while the preloaded allocation shim (fishim.c)
**  makes the sequential method fail on one process.
**
**  Both methods gather the graph on every process, run a sequential
**  strategy on every copy and keep the best result, which the process
**  that holds it sends to the others. A process on which the sequential
**  strategy failed has no result to offer, and the reduction that
**  selects the best one skips it: the method succeeds with the result
**  of another process, on every process, and the active graph it
**  returns is consistent.
**
**  Usage: test_dgraph_sq_method_fail bipart|separate graph_file
**    with, in the environment, FI_NTH (the allocation that fails),
**    FI_RANK (the process on which it fails) and FI_FROM (the routine
**    whose allocations are counted).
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
#include "../libscotch/dgraph.h"
#include "../libscotch/dmapping.h"
#include "../libscotch/bdgraph.h"
#include "../libscotch/bdgraph_bipart_st.h"
#include "../libscotch/vdgraph.h"
#include "../libscotch/vdgraph_separate_st.h"

#include "ptscotch.h"
#include "../_common/fishim.h"

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  MPI_Comm            chekcomm;                   /* Communicator of the test, for processes to meet after the call */
  int                 procglbnbr;
  int                 proclocnum;
  SCOTCH_Dgraph       orggrafdat;
  Dgraph *            orggrafptr;
  SCOTCH_Arch         archdat;
  ArchDom             domnorg;
  ArchDom             domnsubtab[2];
  Bdgraph             bipgrafdat;                 /* Active graph for bipartitioning */
  Vdgraph             sepgrafdat;                 /* Active graph for separation     */
  Context             contdat;
  Strat *             straptr;
  FILE *              fileptr;
  int                 bipaval;                    /* Whether bipartitioning is tested */
  int                 reduloctab[2];
  int                 reduglbtab[2];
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

  if ((argc != 3) ||
      ((strcmp (argv[1], "bipart") != 0) && (strcmp (argv[1], "separate") != 0))) {
    SCOTCH_errorPrint ("usage: %s bipart|separate graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }
  bipaval = (strcmp (argv[1], "bipart") == 0);

  if (fiLoaded () == 0) {                         /* No allocation can fail without the shim */
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    MPI_Finalize ();
    exit (77);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);
  if (MPI_Comm_dup (proccomm, &chekcomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot duplicate communicator");
    exit (EXIT_FAILURE);
  }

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
  orggrafptr = (Dgraph *) &orggrafdat;

  contextInit        (&contdat);
  contextOptionsInit (&contdat);
  if (contextCommit (&contdat) != 0) {
    SCOTCH_errorPrint ("main: cannot commit context");
    exit (EXIT_FAILURE);
  }

  if (bipaval != 0) {                             /* Active graph for two subdomains of same weight, as SCOTCH_dgraphPart() builds it */
    SCOTCH_archInit  (&archdat);
    SCOTCH_archCmplt (&archdat, 2);
    archDomFrst ((Arch *) &archdat, &domnorg);
    if (archDomBipart ((Arch *) &archdat, &domnorg, &domnsubtab[0], &domnsubtab[1]) != 0) {
      SCOTCH_errorPrint ("main: cannot bipartition domain");
      exit (EXIT_FAILURE);
    }
    if (bdgraphInit (&bipgrafdat, orggrafptr, NULL, (Arch *) &archdat, domnsubtab) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize active graph (1)");
      exit (EXIT_FAILURE);
    }
    bipgrafdat.contptr = &contdat;

    straptr = stratInit (&bdgraphbipartststratab, "q{strat=h}"); /* Sequential method is greedy graph growing */
  }
  else {                                          /* Active graph as hdgraphOrderNd() builds it */
    sepgrafdat.s            = *orggrafptr;
    sepgrafdat.s.flagval   &= ~DGRAPHFREEALL;     /* Arrays belong to the original graph */
    sepgrafdat.s.vlblloctax = NULL;
    if (((sepgrafdat.fronloctab = (Gnum *)      memAlloc (sepgrafdat.s.vertlocnbr * sizeof (Gnum)))      == NULL) ||
        ((sepgrafdat.partgsttax = (GraphPart *) memAlloc (sepgrafdat.s.vertgstnbr * sizeof (GraphPart))) == NULL)) {
      SCOTCH_errorPrint ("main: out of memory");
      exit (EXIT_FAILURE);
    }
    sepgrafdat.partgsttax -= sepgrafdat.s.baseval;
    sepgrafdat.levlnum     = 0;
    sepgrafdat.contptr     = &contdat;
    vdgraphZero (&sepgrafdat);

    straptr = stratInit (&vdgraphseparateststratab, "q{strat=h}");
  }
  if (straptr == NULL) {
    SCOTCH_errorPrint ("main: invalid strategy");
    exit (EXIT_FAILURE);
  }

  fiArm (-1);                                     /* Allocation of FI_NTH fails on process of FI_RANK */
  o = (bipaval != 0)
      ? bdgraphBipartSt   (&bipgrafdat, straptr)
      : vdgraphSeparateSt (&sepgrafdat, straptr);
  reduloctab[0] = fiDisarm ();
  reduloctab[1] = (o != 0) ? 1 : 0;

  if (MPI_Allreduce (reduloctab, reduglbtab, 2, MPI_INT, MPI_SUM, chekcomm) != MPI_SUCCESS) { /* Processes meet again, if all of them returned */
    SCOTCH_errorPrint ("main: communication error");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[0] != 1) {                       /* The sequential method must have failed on one process, and only one */
    SCOTCH_errorPrint ("main: allocation failed on %d processes", reduglbtab[0]);
    MPI_Finalize ();
    exit (77);
  }
  if (reduglbtab[1] != 0) {
    SCOTCH_errorPrint ("main: %s failed on %d of %d processes, though the sequential method succeeded on %d of them",
                       (bipaval != 0) ? "bipartitioning" : "separation", reduglbtab[1], procglbnbr, procglbnbr - 1);
    MPI_Finalize ();
    exit (EXIT_FAILURE);
  }

  if (bipaval != 0) {
    if (bdgraphCheck (&bipgrafdat) != 0) {
      SCOTCH_errorPrint ("main: inconsistent bipartition");
      MPI_Finalize ();
      exit (EXIT_FAILURE);
    }
    if ((bipgrafdat.compglbsize0 == 0) || (bipgrafdat.compglbsize0 == bipgrafdat.s.vertglbnbr)) {
      SCOTCH_errorPrint ("main: empty part");
      exit (EXIT_FAILURE);
    }
    bdgraphExit     (&bipgrafdat);
    SCOTCH_archExit (&archdat);
  }
  else {
    if (vdgraphCheck (&sepgrafdat) != 0) {
      SCOTCH_errorPrint ("main: inconsistent separator");
      MPI_Finalize ();
      exit (EXIT_FAILURE);
    }
    if ((sepgrafdat.compglbsize[0] == 0) || (sepgrafdat.compglbsize[1] == 0)) {
      SCOTCH_errorPrint ("main: empty part");
      exit (EXIT_FAILURE);
    }
    vdgraphExit (&sepgrafdat);
  }

  stratExit          (straptr);
  SCOTCH_dgraphExit  (&orggrafdat);
  contextExit        (&contdat);

  MPI_Comm_free (&chekcomm);
  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
