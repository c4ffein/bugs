/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test partitions a distributed 40 x 40 grid with the ParMeTiS
**  v3 compatibility routine ParMETIS_V3_PartKway(), and checks that
**  every part holds no more than its share of the vertex load, within
**  the imbalance ratio that was asked for: load (p) <= ubvec * tpwgts
**  (p) * total load, which is what ubvec and tpwgts mean in the
**  ParMeTiS interface.
**
**  The graph has ncon loads per vertex, interleaved as ParMeTiS wants
**  them. The compatibility library balances the first one only: the
**  check is on the first one. The others are of another magnitude and
**  have other targets, so that reading the arrays without their stride
**  cannot yield the expected partition.
**
**  The target weights of the first constraint are given on the command
**  line, one per part. Without any, the graph is split into four parts
**  of equal weight.
**
**  An imbalance ratio below 1 cannot be honored (not all parts can be
**  lighter than the average): the routine must return an error, on
**  every process.
**
**  usage: test_libparmetis_part_balance ncon ubvec [weight ...]
*/

#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ptscotch.h"
#include "parmetis.h"                             /* Our "parmetis.h" file */

#define GRIDDIMX                    40
#define GRIDDIMY                    40
#define VERTNBR                     (GRIDDIMX * GRIDDIMY)
#define NCONMAX                     4
#define PARTMAX                     16
#define PROCMAX                     GRIDDIMY      /* At least one row of the grid per process */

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
  int                 procglbnbr;
  int                 proclocnum;
  int                 procnum;
  static SCOTCH_Num   vertloctab[VERTNBR + 1];
  static SCOTCH_Num   edgeloctab[VERTNBR * 4];
  static SCOTCH_Num   veloloctab[VERTNBR * NCONMAX];
  static SCOTCH_Num   partloctab[VERTNBR];
  SCOTCH_Num          procvrttab[PROCMAX + 1];
  float               tpwgtab[PARTMAX * NCONMAX]; /* Target weights of part p for constraint c at [p * ncon + c] */
  float               ubvetab[NCONMAX];
  double              loadloctab[PARTMAX + 1];    /* Load of each part, for the first constraint, then their sum */
  double              loadglbtab[PARTMAX + 1];
  SCOTCH_Num          options[4] = { 0, 0, 0, 0 };
  SCOTCH_Num          wgtflag = 2;                /* Vertex loads only */
  SCOTCH_Num          numflag = 0;
  SCOTCH_Num          nconval;
  SCOTCH_Num          nconnum;
  SCOTCH_Num          partnbr;
  SCOTCH_Num          partnum;
  SCOTCH_Num          edgecut;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertlocnum;
  SCOTCH_Num          edgelocnum;
  double              ubveval;
  int                 cheklocval;
  int                 chekglbval;
  int                 o;
#ifdef SCOTCH_PTHREAD
  int                 thrdprolvl;
#endif /* SCOTCH_PTHREAD */

  SCOTCH_errorProg (argv[0]);

#ifdef SCOTCH_PTHREAD
  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize (1)");
    exit (EXIT_FAILURE);
  }
#else /* SCOTCH_PTHREAD */
  if (MPI_Init (&argc, &argv) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize (2)");
    exit (EXIT_FAILURE);
  }
#endif /* SCOTCH_PTHREAD */

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_size (proccomm, &procglbnbr);
  MPI_Comm_rank (proccomm, &proclocnum);

  if (argc < 3) {
    SCOTCH_errorPrint ("usage: %s ncon ubvec [weight ...]", argv[0]);
    exit (EXIT_FAILURE);
  }
  nconval = (SCOTCH_Num) atol (argv[1]);
  ubveval = atof (argv[2]);
  partnbr = (argc > 3) ? (SCOTCH_Num) (argc - 3) : 4;
  if ((nconval < 1) || (nconval > NCONMAX) || (partnbr > PARTMAX) || (procglbnbr > PROCMAX)) {
    SCOTCH_errorPrint ("main: invalid parameters");
    exit (EXIT_FAILURE);
  }

  for (procnum = 0; procnum <= procglbnbr; procnum ++) /* Whole rows of the grid on every process */
    procvrttab[procnum] = (SCOTCH_Num) ((GRIDDIMY * procnum) / procglbnbr) * GRIDDIMX;
  vertlocnbr = procvrttab[proclocnum + 1] - procvrttab[proclocnum];

  for (vertlocnum = edgelocnum = 0; vertlocnum < vertlocnbr; vertlocnum ++) { /* Build local part of grid graph */
    SCOTCH_Num          vertglbnum;

    vertglbnum = procvrttab[proclocnum] + vertlocnum;
    vertloctab[vertlocnum] = edgelocnum;
    if ((vertglbnum % GRIDDIMX) > 0)
      edgeloctab[edgelocnum ++] = vertglbnum - 1;
    if ((vertglbnum % GRIDDIMX) < (GRIDDIMX - 1))
      edgeloctab[edgelocnum ++] = vertglbnum + 1;
    if (vertglbnum >= GRIDDIMX)
      edgeloctab[edgelocnum ++] = vertglbnum - GRIDDIMX;
    if (vertglbnum < (VERTNBR - GRIDDIMX))
      edgeloctab[edgelocnum ++] = vertglbnum + GRIDDIMX;

    veloloctab[vertlocnum * nconval] = 1 + (vertglbnum * 7) % 10; /* First constraint: loads from 1 to 10 */
    for (nconnum = 1; nconnum < nconval; nconnum ++)
      veloloctab[vertlocnum * nconval + nconnum] = 1000 + vertglbnum;
  }
  vertloctab[vertlocnbr] = edgelocnum;

  for (partnum = 0; partnum < partnbr; partnum ++) {
    tpwgtab[partnum * nconval] = (argc > 3) ? (float) atof (argv[3 + partnum]) : (1.0F / (float) partnbr);
    for (nconnum = 1; nconnum < nconval; nconnum ++) /* Other constraints: the same weights, in reverse order */
      tpwgtab[partnum * nconval + nconnum] = (argc > 3) ? (float) atof (argv[3 + (partnbr - 1 - partnum)]) : (1.0F / (float) partnbr);
  }
  for (nconnum = 0; nconnum < nconval; nconnum ++)
    ubvetab[nconnum] = (float) ubveval;

  edgecut = -1;
  o = ParMETIS_V3_PartKway (procvrttab, vertloctab, edgeloctab, veloloctab, NULL, &wgtflag, &numflag, &nconval, &partnbr,
                            tpwgtab, ubvetab, options, &edgecut, partloctab, &proccomm);

  if (ubveval < 1.0) {                            /* A ratio that cannot be honored */
    if (o == METIS_OK) {
      SCOTCH_errorPrint ("main: an imbalance ratio of %g is accepted", ubveval);
      exit (EXIT_FAILURE);
    }
    MPI_Finalize ();
    exit (EXIT_SUCCESS);
  }

  if (o != METIS_OK) {
    SCOTCH_errorPrint ("main: cannot partition graph");
    exit (EXIT_FAILURE);
  }

  for (partnum = 0; partnum <= partnbr; partnum ++)
    loadloctab[partnum] = 0.0;
  for (vertlocnum = 0, cheklocval = 0; vertlocnum < vertlocnbr; vertlocnum ++) {
    if ((partloctab[vertlocnum] < 0) || (partloctab[vertlocnum] >= partnbr)) {
      cheklocval = 1;
      break;
    }
    loadloctab[partloctab[vertlocnum]] += (double) veloloctab[vertlocnum * nconval];
    loadloctab[partnbr]                += (double) veloloctab[vertlocnum * nconval];
  }
  MPI_Allreduce (&cheklocval, &chekglbval, 1, MPI_INT, MPI_MAX, proccomm);
  if (chekglbval != 0) {
    SCOTCH_errorPrint ("main: invalid partition");
    exit (EXIT_FAILURE);
  }
  MPI_Allreduce (loadloctab, loadglbtab, (int) partnbr + 1, MPI_DOUBLE, MPI_SUM, proccomm);

  for (partnum = 0; partnum < partnbr; partnum ++) {
    if (loadglbtab[partnum] > (ubveval * (double) tpwgtab[partnum * nconval] * loadglbtab[partnbr])) {
      SCOTCH_errorPrint ("main: part %ld holds %.4f of the load, which is %.4f times its target of %.4f, for an imbalance ratio of %g",
                         (long) partnum, loadglbtab[partnum] / loadglbtab[partnbr],
                         loadglbtab[partnum] / ((double) tpwgtab[partnum * nconval] * loadglbtab[partnbr]),
                         (double) tpwgtab[partnum * nconval], ubveval);
      exit (EXIT_FAILURE);
    }
  }

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
