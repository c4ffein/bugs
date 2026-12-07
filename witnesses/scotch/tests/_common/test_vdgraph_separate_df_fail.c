/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test refines the separator of a band graph with the diffusion
**  method, vdgraphSeparateDf(), while the preloaded allocation shim
**  (fishim.c) makes one memory allocation of the method fail on one
**  process.
**
**  The graph is a grid whose vertices are numbered row by row: one of
**  its rows is the separator, the rows before it are part 0 and the
**  rows after it are part 1. The band graph around this separator is
**  built with dgraphBand(), as vdgraphSeparateBd() builds it before it
**  calls the method, and its ghost edge array is computed beforehand:
**  the allocations that can fail are those of the method itself and of
**  the halo exchanges that it performs.
**
**  A separation that fails on one process must fail on all of them:
**  every process returns, and every process returns an error. A process
**  that waits forever for a process which gave up makes the test time
**  out.
**
**  Usage: test_vdgraph_separate_df_fail graph_file row_size separator_row
**    with, in the environment, FI_NTH (the allocation that fails) and
**    FI_RANK (the process on which it fails).
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/context.h"
#include "../libscotch/dgraph.h"
#include "../libscotch/vdgraph.h"
#include "../libscotch/vdgraph_separate_df.h"

#include "ptscotch.h"
#include "../_common/fishim.h"

#define BANDDISTVAL                 3             /* Width of the band graph         */
#define DIFFPASSNBR                 3             /* Number of passes of the method  */

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 procglbnbr;
  int                 proclocnum;
  int                 thrdprolvl;
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Dgraph *     libgrafptr;                 /* Graph, as the library routines get it */
  Dgraph *            grafptr;
  CONTEXTDECL        (libgrafptr);
  Vdgraph             bandgrafdat;                /* Band graph, with its two anchor vertices per process */
  VdgraphSeparateDfParam  paradat;
  FILE *              fileptr;
  Gnum                rowsiz;
  Gnum                rowsep;
  GraphPart *         partgsttax;                 /* Parts of the vertices of the grid         */
  Gnum *              fronloctab;                 /* Local vertices of its separator           */
  Gnum                comploctab[6];              /* Loads, then sizes, of its three parts     */
  Gnum                compglbtab[6];
  Gnum * const        complocload = comploctab;
  Gnum * const        complocsize = comploctab + 3;
  Gnum * const        compglbload = compglbtab;
  Gnum * const        compglbsize = compglbtab + 3;
  Gnum                vertlocnum;
  Gnum                vertlocadj;
  Gnum                bandvertlocnbr1;            /* Number of band vertices in part 1         */
  Gnum                bandvertlocancadj;          /* Load that the anchor vertices stand for   */
  Gnum                reduloctab[3];
  Gnum                reduglbtab[3];
  int                 chekloctab[2];
  int                 chekglbtab[2];
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize MPI");
    exit (EXIT_FAILURE);
  }

  if (argc != 4) {
    SCOTCH_errorPrint ("usage: %s graph_file row_size separator_row", argv[0]);
    exit (EXIT_FAILURE);
  }
  rowsiz = (Gnum) atol (argv[2]);
  rowsep = (Gnum) atol (argv[3]);

  if (fiLoaded () == 0) {                         /* No allocation can fail without the shim */
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    MPI_Finalize ();
    exit (77);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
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

  libgrafptr = &grafdat;
  if (CONTEXTINIT (libgrafptr)) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }
  grafptr = (Dgraph *) CONTEXTGETOBJECT (libgrafptr);
  if (dgraphGhst (grafptr) != 0) {
    SCOTCH_errorPrint ("main: cannot compute ghost edge array (1)");
    exit (EXIT_FAILURE);
  }

  if (((partgsttax = memAlloc (grafptr->vertgstnbr * sizeof (GraphPart))) == NULL) ||
      ((fronloctab = memAlloc (grafptr->vertlocnbr * sizeof (Gnum)))      == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  memSet (partgsttax, 0, grafptr->vertgstnbr * sizeof (GraphPart));
  partgsttax -= grafptr->baseval;

  memSet (comploctab, 0, 6 * sizeof (Gnum));
  vertlocadj = grafptr->procvrttab[proclocnum] - grafptr->baseval; /* Global number of first local vertex, from 0 */
  for (vertlocnum = grafptr->baseval; vertlocnum < grafptr->vertlocnnd; vertlocnum ++) {
    Gnum                rownum;
    int                 partval;

    rownum  = (vertlocnum - grafptr->baseval + vertlocadj) / rowsiz;
    partval = (rownum < rowsep) ? 0 : ((rownum > rowsep) ? 1 : 2);
    partgsttax[vertlocnum] = (GraphPart) partval;
    if (partval == 2)
      fronloctab[complocsize[2]] = vertlocnum;
    complocload[partval] += (grafptr->veloloctax != NULL) ? grafptr->veloloctax[vertlocnum] : 1;
    complocsize[partval] ++;
  }
  if (MPI_Allreduce (comploctab, compglbtab, 6, GNUM_MPI, MPI_SUM, proccomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: communication error (1)");
    exit (EXIT_FAILURE);
  }
  if ((compglbsize[0] == 0) || (compglbsize[1] == 0) || (compglbsize[2] == 0)) {
    SCOTCH_errorPrint ("main: row %ld does not separate the graph", (long) rowsep);
    exit (EXIT_FAILURE);
  }

  if (dgraphBand (grafptr, complocsize[2], fronloctab, partgsttax,
                  complocload[0] + complocload[2], complocload[1], BANDDISTVAL,
                  &bandgrafdat.s, &bandgrafdat.fronloctab, &bandgrafdat.partgsttax,
                  NULL, &bandvertlocnbr1, &bandvertlocancadj, CONTEXTGETDATA (libgrafptr)) != 0) {
    SCOTCH_errorPrint ("main: cannot create band graph");
    exit (EXIT_FAILURE);
  }
  bandgrafdat.complocsize[0] = bandgrafdat.s.vertlocnbr - (bandvertlocnbr1 + 1) - complocsize[2]; /* As vdgraphSeparateBd() does */
  bandgrafdat.complocsize[1] = bandvertlocnbr1 + 1;
  bandgrafdat.complocsize[2] = complocsize[2];
  reduloctab[0] = bandgrafdat.complocsize[0];
  reduloctab[1] = bandgrafdat.complocsize[1];
  reduloctab[2] = bandvertlocancadj;
  if (MPI_Allreduce (reduloctab, reduglbtab, 3, GNUM_MPI, MPI_SUM, proccomm) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: communication error (2)");
    exit (EXIT_FAILURE);
  }
  bandgrafdat.compglbsize[0] = reduglbtab[0];
  bandgrafdat.compglbsize[1] = reduglbtab[1];
  bandgrafdat.compglbsize[2] = compglbsize[2];
  bandgrafdat.compglbload[0] = compglbload[0] + reduglbtab[2];
  bandgrafdat.compglbload[1] = compglbload[1] + reduglbtab[2];
  bandgrafdat.compglbload[2] = compglbload[2];
  bandgrafdat.compglbloaddlt = compglbload[0] - compglbload[1];
  bandgrafdat.complocload[0] = complocload[0] + bandvertlocancadj;
  bandgrafdat.complocload[1] = complocload[1] + bandvertlocancadj;
  bandgrafdat.complocload[2] = complocload[2];
  bandgrafdat.levlnum        = 0;
  bandgrafdat.contptr        = CONTEXTGETDATA (libgrafptr);

  if (dgraphGhst (&bandgrafdat.s) != 0) {         /* So that the method does not have to do it */
    SCOTCH_errorPrint ("main: cannot compute ghost edge array (2)");
    exit (EXIT_FAILURE);
  }

  paradat.partval = 0;                            /* Default parameters of the method, but for the number of passes */
  paradat.passnbr = DIFFPASSNBR;
  paradat.cdifval = 1.0;
  paradat.cremval = 0.0;
  paradat.deltval = 0.2;

  fiArm (-1);                                     /* Allocation of FI_NTH fails on process of FI_RANK */
  o = vdgraphSeparateDf (&bandgrafdat, &paradat);
  chekloctab[0] = fiDisarm ();
  chekloctab[1] = (o != 0) ? 1 : 0;

  if (MPI_Allreduce (chekloctab, chekglbtab, 2, MPI_INT, MPI_SUM, proccomm) != MPI_SUCCESS) { /* Processes meet again, if all of them returned */
    SCOTCH_errorPrint ("main: communication error (3)");
    exit (EXIT_FAILURE);
  }
  if (chekglbtab[0] == 0) {                       /* Allocation to fail does not exist: nothing was tested */
    SCOTCH_errorPrint ("main: no allocation failed");
    MPI_Finalize ();
    exit (77);
  }
  if (chekglbtab[1] != procglbnbr) {
    SCOTCH_errorPrint ("main: separation failed on %d of %d processes only", chekglbtab[1], procglbnbr);
    exit (EXIT_FAILURE);
  }

  vdgraphExit (&bandgrafdat);
  memFree     (fronloctab);
  memFree     (partgsttax + grafptr->baseval);
  CONTEXTEXIT (libgrafptr);
  SCOTCH_dgraphExit (&grafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
