/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test partitions a 40 x 40 grid with one of the MeTiS v5
**  compatibility routines, and checks that every part holds no more
**  than its share of the vertex load, within the imbalance ratio that
**  was asked for: load (p) <= ubvec * tpwgts (p) * total load, which
**  is what ubvec and tpwgts mean in the MeTiS v5 interface.
**
**  The graph has ncon loads per vertex, interleaved as MeTiS wants
**  them. The compatibility library balances the first one only: the
**  check is on the first one. The others are of another magnitude and
**  have other targets, so that reading the arrays without their stride
**  cannot yield the expected partition.
**
**  The target weights of the first constraint are given on the command
**  line, one per part. Without any, the graph is split into four parts
**  of equal weight (tpwgts is NULL).
**
**  An imbalance ratio below 1 cannot be honored (not all parts can be
**  lighter than the average): the routine must return an error.
**
**  usage: test_libmetis_part_balance kway|recursive ncon ubvec [weight ...]
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"
#define SCOTCH_METIS_VERSION        5
#include "metis.h"                                /* Our "metis.h" file */

#define GRIDDIMX                    40
#define GRIDDIMY                    40
#define VERTNBR                     (GRIDDIMX * GRIDDIMY)
#define NCONMAX                     4
#define PARTMAX                     16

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
  static SCOTCH_Num   verttab[VERTNBR + 1];
  static SCOTCH_Num   edgetab[VERTNBR * 4];
  static SCOTCH_Num   velotab[VERTNBR * NCONMAX];
  static SCOTCH_Num   parttab[VERTNBR];
  double              tpwgtab[PARTMAX * NCONMAX]; /* Target weights of part p for constraint c at [p * ncon + c] */
  double              ubvetab[NCONMAX];
  double              loadtab[PARTMAX];           /* Load of each part, for the first constraint */
  double              loadsum;
  SCOTCH_Num          options[METIS_NOPTIONS];
  SCOTCH_Num          vertnbr = VERTNBR;
  SCOTCH_Num          nconval;
  SCOTCH_Num          nconnum;
  SCOTCH_Num          partnbr;
  SCOTCH_Num          partnum;
  SCOTCH_Num          objval;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenum;
  double              ubveval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc < 4) ||
      ((strcmp (argv[1], "kway") != 0) && (strcmp (argv[1], "recursive") != 0))) {
    SCOTCH_errorPrint ("usage: %s kway|recursive ncon ubvec [weight ...]", argv[0]);
    exit (EXIT_FAILURE);
  }
  nconval = (SCOTCH_Num) atol (argv[2]);
  ubveval = atof (argv[3]);
  partnbr = (argc > 4) ? (SCOTCH_Num) (argc - 4) : 4;
  if ((nconval < 1) || (nconval > NCONMAX) || (partnbr > PARTMAX)) {
    SCOTCH_errorPrint ("main: invalid parameters");
    exit (EXIT_FAILURE);
  }

  for (vertnum = edgenum = 0; vertnum < VERTNBR; vertnum ++) { /* Build grid graph */
    verttab[vertnum] = edgenum;
    if ((vertnum % GRIDDIMX) > 0)
      edgetab[edgenum ++] = vertnum - 1;
    if ((vertnum % GRIDDIMX) < (GRIDDIMX - 1))
      edgetab[edgenum ++] = vertnum + 1;
    if (vertnum >= GRIDDIMX)
      edgetab[edgenum ++] = vertnum - GRIDDIMX;
    if (vertnum < (VERTNBR - GRIDDIMX))
      edgetab[edgenum ++] = vertnum + GRIDDIMX;

    velotab[vertnum * nconval] = 1 + (vertnum * 7) % 10; /* First constraint: loads from 1 to 10 */
    for (nconnum = 1; nconnum < nconval; nconnum ++)
      velotab[vertnum * nconval + nconnum] = 1000 + vertnum;
  }
  verttab[VERTNBR] = edgenum;

  for (partnum = 0; partnum < partnbr; partnum ++) {
    tpwgtab[partnum * nconval] = (argc > 4) ? atof (argv[4 + partnum]) : (1.0 / (double) partnbr);
    for (nconnum = 1; nconnum < nconval; nconnum ++) /* Other constraints: the same weights, in reverse order */
      tpwgtab[partnum * nconval + nconnum] = (argc > 4) ? atof (argv[4 + (partnbr - 1 - partnum)]) : (1.0 / (double) partnbr);
  }
  for (nconnum = 0; nconnum < nconval; nconnum ++)
    ubvetab[nconnum] = ubveval;

  METIS_SetDefaultOptions (options);
  options[METIS_OPTION_NUMBERING] = 0;

  objval = -1;
  o = (strcmp (argv[1], "kway") == 0)
      ? METIS_PartGraphKway      (&vertnbr, &nconval, verttab, edgetab, velotab, NULL, NULL, &partnbr,
                                  (argc > 4) ? tpwgtab : NULL, ubvetab, options, &objval, parttab)
      : METIS_PartGraphRecursive (&vertnbr, &nconval, verttab, edgetab, velotab, NULL, NULL, &partnbr,
                                  (argc > 4) ? tpwgtab : NULL, ubvetab, options, &objval, parttab);

  if (ubveval < 1.0) {                            /* A ratio that cannot be honored */
    if (o == METIS_OK) {
      SCOTCH_errorPrint ("main: an imbalance ratio of %g is accepted", ubveval);
      exit (EXIT_FAILURE);
    }
    exit (EXIT_SUCCESS);
  }

  if (o != METIS_OK) {
    SCOTCH_errorPrint ("main: cannot partition graph");
    exit (EXIT_FAILURE);
  }

  for (partnum = 0; partnum < partnbr; partnum ++)
    loadtab[partnum] = 0.0;
  for (vertnum = 0, loadsum = 0.0; vertnum < VERTNBR; vertnum ++) {
    if ((parttab[vertnum] < 0) || (parttab[vertnum] >= partnbr)) {
      SCOTCH_errorPrint ("main: invalid partition");
      exit (EXIT_FAILURE);
    }
    loadtab[parttab[vertnum]] += (double) velotab[vertnum * nconval];
    loadsum                   += (double) velotab[vertnum * nconval];
  }
  for (partnum = 0; partnum < partnbr; partnum ++) {
    if (loadtab[partnum] > (ubveval * tpwgtab[partnum * nconval] * loadsum)) {
      SCOTCH_errorPrint ("main: part %ld holds %.4f of the load, which is %.4f times its target of %.4f, for an imbalance ratio of %g",
                         (long) partnum, loadtab[partnum] / loadsum,
                         loadtab[partnum] / (tpwgtab[partnum * nconval] * loadsum), tpwgtab[partnum * nconval], ubveval);
      exit (EXIT_FAILURE);
    }
  }

  exit (EXIT_SUCCESS);
}
