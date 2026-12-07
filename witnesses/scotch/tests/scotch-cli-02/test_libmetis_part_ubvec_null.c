/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test partitions a 8 x 8 grid into four parts with one of the
**  MeTiS v5 compatibility routines, giving it no imbalance tolerance
**  array (ubvec is NULL, which stands for the default tolerance in the
**  MeTiS v5 interface), and checks that it yields a partition.
**
**  usage: test_libmetis_part_ubvec_null kway|recursive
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
  SCOTCH_Num          partcnttab[PARTNBR];
  SCOTCH_Num          vertnbr = VERTNBR;
  SCOTCH_Num          nconval = 1;
  SCOTCH_Num          partnbr = PARTNBR;
  SCOTCH_Num          objval;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenum;
  SCOTCH_Num          partnum;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 2) ||
      ((strcmp (argv[1], "kway") != 0) && (strcmp (argv[1], "recursive") != 0))) {
    SCOTCH_errorPrint ("usage: %s kway|recursive", argv[0]);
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
    parttab[vertnum] = -1;
  }
  verttab[VERTNBR] = edgenum;

  objval = -1;
  o = (strcmp (argv[1], "kway") == 0)
      ? METIS_PartGraphKway      (&vertnbr, &nconval, verttab, edgetab, NULL, NULL, NULL, &partnbr, NULL, NULL, NULL, &objval, parttab)
      : METIS_PartGraphRecursive (&vertnbr, &nconval, verttab, edgetab, NULL, NULL, NULL, &partnbr, NULL, NULL, NULL, &objval, parttab);
  if (o != METIS_OK) {
    SCOTCH_errorPrint ("main: cannot partition graph");
    exit (EXIT_FAILURE);
  }

  memset (partcnttab, 0, PARTNBR * sizeof (SCOTCH_Num));
  for (vertnum = 0; vertnum < VERTNBR; vertnum ++) {
    if ((parttab[vertnum] < 0) || (parttab[vertnum] >= PARTNBR)) {
      SCOTCH_errorPrint ("main: invalid partition (1)");
      exit (EXIT_FAILURE);
    }
    partcnttab[parttab[vertnum]] ++;
  }
  for (partnum = 0; partnum < PARTNBR; partnum ++) {
    if (partcnttab[partnum] == 0) {
      SCOTCH_errorPrint ("main: invalid partition (2)");
      exit (EXIT_FAILURE);
    }
  }
  if (objval <= 0) {                              /* Four non-empty parts of a connected graph cut edges */
    SCOTCH_errorPrint ("main: invalid objective value");
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
