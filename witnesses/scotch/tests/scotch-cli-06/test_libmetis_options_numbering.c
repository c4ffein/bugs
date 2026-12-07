/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls a MeTiS v5 compatibility routine with an option
**  array in which every entry is -1, the value that means "default" in
**  the MeTiS v5 interface, and optionally another value for the
**  numbering option. The arrays are numbered from 0.
**
**  With the default numbering (-1, or 0) the routine must succeed and
**  yield parts, or a permutation, numbered from 0. A numbering that is
**  neither 0 nor 1 (C or Fortran style) must be refused.
**
**  usage: test_libmetis_options_numbering kway|recursive|nodend|meshdual [numbering]
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"
#define SCOTCH_METIS_VERSION        5
#include "metis.h"                                /* Our "metis.h" file */

#define GRIDDIMX                    8
#define GRIDDIMY                    8
#define VERTNBR                     (GRIDDIMX * GRIDDIMY)
#define PARTNBR                     4

#define ELEMNBR                     6             /* The mesh of test_libmetis_dual.c: six triangles around node 1 */
#define NODENBR                     7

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
  SCOTCH_Num          verttab[VERTNBR + 1];
  SCOTCH_Num          edgetab[VERTNBR * 4];
  SCOTCH_Num          parttab[VERTNBR];
  SCOTCH_Num          permtab[VERTNBR];
  SCOTCH_Num          peritab[VERTNBR];
  SCOTCH_Num          eparttab[ELEMNBR];
  SCOTCH_Num          nparttab[NODENBR];
  SCOTCH_Num          options[METIS_NOPTIONS];
  SCOTCH_Num          vertnbr = VERTNBR;
  SCOTCH_Num          nconval = 1;
  SCOTCH_Num          partnbr;
  SCOTCH_Num          objval;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenum;
  SCOTCH_Num          numbval;
  int                 optinum;
  int                 o;

  SCOTCH_Num          elemnbr = ELEMNBR;
  SCOTCH_Num          nodenbr = NODENBR;
  SCOTCH_Num          ncommon = 2;
  SCOTCH_Num          eptrtab[ELEMNBR + 1] = { 0, 3, 6, 9, 12, 15, 18 };
  SCOTCH_Num          eindtab[ELEMNBR * 3] = { 0, 1, 2, 0, 1, 5, 1, 5, 4, 1, 4, 6, 1, 6, 3, 1, 3, 2 };
  const double        ubvetab[1] = { 1.05 };

  SCOTCH_errorProg (argv[0]);

  if ((argc != 2) && (argc != 3)) {
    SCOTCH_errorPrint ("usage: %s kway|recursive|nodend|meshdual [numbering]", argv[0]);
    exit (EXIT_FAILURE);
  }
  numbval = (argc == 3) ? (SCOTCH_Num) atol (argv[2]) : -1;

  for (vertnum = edgenum = 0; vertnum < VERTNBR; vertnum ++) { /* Build grid graph, numbered from 0 */
    verttab[vertnum] = edgenum;
    if ((vertnum % GRIDDIMX) > 0)
      edgetab[edgenum ++] = vertnum - 1;
    if ((vertnum % GRIDDIMX) < (GRIDDIMX - 1))
      edgetab[edgenum ++] = vertnum + 1;
    if (vertnum >= GRIDDIMX)
      edgetab[edgenum ++] = vertnum - GRIDDIMX;
    if (vertnum < (VERTNBR - GRIDDIMX))
      edgetab[edgenum ++] = vertnum + GRIDDIMX;
    parttab[vertnum] =
    permtab[vertnum] =
    peritab[vertnum] = -1;
  }
  verttab[VERTNBR] = edgenum;

  for (optinum = 0; optinum < METIS_NOPTIONS; optinum ++) /* Every option at its default value */
    options[optinum] = -1;
  options[METIS_OPTION_NUMBERING] = numbval;

  objval = -1;
  if (strcmp (argv[1], "kway") == 0) {
    partnbr = PARTNBR;
    o = METIS_PartGraphKway (&vertnbr, &nconval, verttab, edgetab, NULL, NULL, NULL, &partnbr, NULL, ubvetab, options, &objval, parttab);
  }
  else if (strcmp (argv[1], "recursive") == 0) {
    partnbr = PARTNBR;
    o = METIS_PartGraphRecursive (&vertnbr, &nconval, verttab, edgetab, NULL, NULL, NULL, &partnbr, NULL, ubvetab, options, &objval, parttab);
  }
  else if (strcmp (argv[1], "nodend") == 0)
    o = METIS_NodeND (&vertnbr, verttab, edgetab, NULL, options, permtab, peritab);
  else if (strcmp (argv[1], "meshdual") == 0) {
    partnbr = 2;
    o = METIS_PartMeshDual (&elemnbr, &nodenbr, eptrtab, eindtab, NULL, NULL, &ncommon, &partnbr, NULL, options, &objval, eparttab, nparttab);
  }
  else {
    SCOTCH_errorPrint ("main: invalid routine name");
    exit (EXIT_FAILURE);
  }

  if ((numbval != -1) && (numbval != 0) && (numbval != 1)) { /* Not a numbering */
    if (o == METIS_OK) {
      SCOTCH_errorPrint ("main: a numbering option of %ld is accepted", (long) numbval);
      exit (EXIT_FAILURE);
    }
    exit (EXIT_SUCCESS);
  }

  if (o != METIS_OK) {
    SCOTCH_errorPrint ("main: the routine returns an error");
    exit (EXIT_FAILURE);
  }

  if (strcmp (argv[1], "nodend") == 0) {
    for (vertnum = 0; vertnum < VERTNBR; vertnum ++) {
      if ((permtab[vertnum] < 0) || (permtab[vertnum] >= VERTNBR) ||
          (peritab[permtab[vertnum]] != vertnum)) {
        SCOTCH_errorPrint ("main: invalid permutation");
        exit (EXIT_FAILURE);
      }
    }
  }
  else if (strcmp (argv[1], "meshdual") == 0) {
    SCOTCH_Num          elemnum;
    SCOTCH_Num          nodenum;

    for (elemnum = 0; elemnum < ELEMNBR; elemnum ++) {
      if ((eparttab[elemnum] < 0) || (eparttab[elemnum] >= partnbr)) {
        SCOTCH_errorPrint ("main: invalid element partition");
        exit (EXIT_FAILURE);
      }
    }
    for (nodenum = 0; nodenum < NODENBR; nodenum ++) {
      if ((nparttab[nodenum] < 0) || (nparttab[nodenum] >= partnbr)) {
        SCOTCH_errorPrint ("main: invalid node partition");
        exit (EXIT_FAILURE);
      }
    }
  }
  else {
    for (vertnum = 0; vertnum < VERTNBR; vertnum ++) {
      if ((parttab[vertnum] < 0) || (parttab[vertnum] >= PARTNBR)) {
        SCOTCH_errorPrint ("main: invalid partition");
        exit (EXIT_FAILURE);
      }
    }
  }

  exit (EXIT_SUCCESS);
}
