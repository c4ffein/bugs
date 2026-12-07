/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test partitions a 40 x 40 grid into four parts with one of the
**  MeTiS v5 compatibility routines, asking through the option array
**  for one of the two objectives of the MeTiS v5 interface, the edge
**  cut or the total communication volume, with or without an array of
**  vertex communication sizes (vsize). It checks that the objective
**  value which the routine yields is the value, for the partition it
**  yields, of the objective that was asked for.
**
**  usage: test_libmetis_part_objtype kway|recursive cut|vol vsize|novsize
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
  static SCOTCH_Num   verttab[VERTNBR + 1];
  static SCOTCH_Num   edgetab[VERTNBR * 4];
  static SCOTCH_Num   vsiztab[VERTNBR];
  static SCOTCH_Num   parttab[VERTNBR];
  SCOTCH_Num          options[METIS_NOPTIONS];
  const double        ubvetab[1] = { 1.05 };
  SCOTCH_Num          vertnbr = VERTNBR;
  SCOTCH_Num          nconval = 1;
  SCOTCH_Num          partnbr = PARTNBR;
  SCOTCH_Num          objval;
  SCOTCH_Num          cutval;                     /* Number of edges between parts                                */
  SCOTCH_Num          volval;                     /* Sum, over the vertices, of size times number of other parts */
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenum;
  int                 voluflag;                   /* Objective is the communication volume */
  int                 vsizflag;                   /* A vsize array is given                */
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 4) ||
      ((strcmp (argv[1], "kway")  != 0) && (strcmp (argv[1], "recursive") != 0)) ||
      ((strcmp (argv[2], "cut")   != 0) && (strcmp (argv[2], "vol")       != 0)) ||
      ((strcmp (argv[3], "vsize") != 0) && (strcmp (argv[3], "novsize")   != 0))) {
    SCOTCH_errorPrint ("usage: %s kway|recursive cut|vol vsize|novsize", argv[0]);
    exit (EXIT_FAILURE);
  }
  voluflag = (strcmp (argv[2], "vol")   == 0);
  vsizflag = (strcmp (argv[3], "vsize") == 0);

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

    vsiztab[vertnum] = 1 + (vertnum % 7);
    parttab[vertnum] = -1;
  }
  verttab[VERTNBR] = edgenum;

  METIS_SetDefaultOptions (options);
  options[METIS_OPTION_NUMBERING] = 0;
  options[METIS_OPTION_OBJTYPE]   = (voluflag != 0) ? METIS_OBJTYPE_VOL : METIS_OBJTYPE_CUT;

  objval = -1;
  o = (strcmp (argv[1], "kway") == 0)
      ? METIS_PartGraphKway      (&vertnbr, &nconval, verttab, edgetab, NULL, (vsizflag != 0) ? vsiztab : NULL, NULL,
                                  &partnbr, NULL, ubvetab, options, &objval, parttab)
      : METIS_PartGraphRecursive (&vertnbr, &nconval, verttab, edgetab, NULL, (vsizflag != 0) ? vsiztab : NULL, NULL,
                                  &partnbr, NULL, ubvetab, options, &objval, parttab);
  if (o != METIS_OK) {
    SCOTCH_errorPrint ("main: cannot partition graph");
    exit (EXIT_FAILURE);
  }

  for (vertnum = 0; vertnum < VERTNBR; vertnum ++) {
    if ((parttab[vertnum] < 0) || (parttab[vertnum] >= PARTNBR)) {
      SCOTCH_errorPrint ("main: invalid partition");
      exit (EXIT_FAILURE);
    }
  }

  for (vertnum = 0, cutval = volval = 0; vertnum < VERTNBR; vertnum ++) {
    int                 flagtab[PARTNBR];         /* Parts seen among the neighbors of the vertex */

    memset (flagtab, 0, PARTNBR * sizeof (int));
    flagtab[parttab[vertnum]] = 1;
    for (edgenum = verttab[vertnum]; edgenum < verttab[vertnum + 1]; edgenum ++) {
      SCOTCH_Num          partend;

      partend = parttab[edgetab[edgenum]];
      if (partend != parttab[vertnum])
        cutval ++;
      if (flagtab[partend] == 0) {
        flagtab[partend] = 1;
        volval += (vsizflag != 0) ? vsiztab[vertnum] : 1;
      }
    }
  }
  cutval /= 2;                                    /* Every cut edge was seen from its two ends */

  if (objval != ((voluflag != 0) ? volval : cutval)) {
    SCOTCH_errorPrint ("main: the objective value is %ld, when the %s of the partition is %ld (its %s is %ld)",
                       (long) objval,
                       (voluflag != 0) ? "communication volume" : "edge cut", (long) ((voluflag != 0) ? volval : cutval),
                       (voluflag != 0) ? "edge cut" : "communication volume", (long) ((voluflag != 0) ? cutval : volval));
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
