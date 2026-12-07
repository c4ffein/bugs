/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test partitions the elements of a 6 x 6 mesh of quadrangles
**  into three parts with METIS_PartMeshDual(), giving it no element
**  weights and no element sizes, in the ways the interface allows, and
**  checks that it yields a partition.
**
**  The number of elements, ne, is the first cell of an array, the
**  other cells of which hold what could lie behind ne in the memory of a
**  caller: were they taken for element weights, element 1 would weigh
**  more than all the others together and the parts could not hold
**  comparable numbers of elements.
**
**  usage: test_libmetis_dual_null what [base]
**    what : vwgt-ne  : the element weight array is "null" by the Fortran
**                      convention: it is the address of ne
**           vsize-ne : the same for the element size array
**           vol      : the communication volume is asked for through
**                      options[METIS_OPTION_OBJTYPE], vsize being NULL
**           cut      : the edge cut is, all arrays being NULL
**    base : 0 (default) or 1
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"
#define SCOTCH_METIS_VERSION        5
#include "metis.h"                                /* Our "metis.h" file */

#define MESHDIM                     6
#define VELMNBR                     (MESHDIM * MESHDIM)
#define VNODNBR                     ((MESHDIM + 1) * (MESHDIM + 1))
#define PARTNBR                     3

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
  SCOTCH_Num          eptr[VELMNBR + 1];
  SCOTCH_Num          eind[VELMNBR * 4];
  SCOTCH_Num          epart[VELMNBR];
  SCOTCH_Num          npart[VNODNBR];
  SCOTCH_Num          options[METIS_NOPTIONS];
  SCOTCH_Num          partcnttab[PARTNBR];
  SCOTCH_Num          netab[VELMNBR];             /* Number of elements, and what lies behind it */
  SCOTCH_Num          nn = VNODNBR;
  SCOTCH_Num          ncommon = 2;                /* Elements that share an edge are neighbors */
  SCOTCH_Num          nparts = PARTNBR;
  SCOTCH_Num          objval;
  const SCOTCH_Num *  vwgt;
  const SCOTCH_Num *  vsize;
  SCOTCH_Num          baseval;
  SCOTCH_Num          velmnum;
  SCOTCH_Num          vnodnum;
  SCOTCH_Num          edgenum;
  SCOTCH_Num          partnum;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc < 2) || (argc > 3)) {
    SCOTCH_errorPrint ("usage: %s vwgt-ne|vsize-ne|vol|cut [base]", argv[0]);
    exit (EXIT_FAILURE);
  }
  baseval = (argc == 3) ? atoi (argv[2]) : 0;

  netab[0] = VELMNBR;                             /* The only cell METIS_PartMeshDual() has to read */
  netab[1] = 1000000;
  for (velmnum = 2; velmnum < VELMNBR; velmnum ++)
    netab[velmnum] = 1;

  for (velmnum = edgenum = 0; velmnum < VELMNBR; velmnum ++) { /* Build mesh of quadrangles */
    SCOTCH_Num          vnodnum;

    vnodnum = (velmnum / MESHDIM) * (MESHDIM + 1) + (velmnum % MESHDIM) + baseval; /* Lower left node of element */
    eptr[velmnum]    = edgenum + baseval;
    eind[edgenum ++] = vnodnum;
    eind[edgenum ++] = vnodnum + 1;
    eind[edgenum ++] = vnodnum + 1 + (MESHDIM + 1);
    eind[edgenum ++] = vnodnum + (MESHDIM + 1);
    epart[velmnum]   = -1;
  }
  eptr[VELMNBR] = edgenum + baseval;
  for (vnodnum = 0; vnodnum < VNODNBR; vnodnum ++)
    npart[vnodnum] = -1;

  METIS_SetDefaultOptions (options);
  options[METIS_OPTION_NUMBERING] = baseval;

  vwgt  =
  vsize = NULL;
  if (strcmp (argv[1], "vwgt-ne") == 0)           /* Null arrays are passed as ne, as the Fortran interface does */
    vwgt = netab;
  else if (strcmp (argv[1], "vsize-ne") == 0)
    vsize = netab;
  else if (strcmp (argv[1], "vol") == 0)
    options[METIS_OPTION_OBJTYPE] = METIS_OBJTYPE_VOL;
  else if (strcmp (argv[1], "cut") != 0) {
    SCOTCH_errorPrint ("main: invalid parameter");
    exit (EXIT_FAILURE);
  }

  objval = -1;
  o = METIS_PartMeshDual (netab, &nn, eptr, eind, vwgt, vsize, &ncommon, &nparts, NULL, options, &objval, epart, npart);
  if (o != METIS_OK) {
    SCOTCH_errorPrint ("main: cannot partition mesh");
    exit (EXIT_FAILURE);
  }

  memset (partcnttab, 0, PARTNBR * sizeof (SCOTCH_Num));
  for (velmnum = 0; velmnum < VELMNBR; velmnum ++) {
    if ((epart[velmnum] < baseval) || (epart[velmnum] >= (baseval + PARTNBR))) {
      SCOTCH_errorPrint ("main: invalid element partition");
      exit (EXIT_FAILURE);
    }
    partcnttab[epart[velmnum] - baseval] ++;
  }
  for (vnodnum = 0; vnodnum < VNODNBR; vnodnum ++) {
    if ((npart[vnodnum] < baseval) || (npart[vnodnum] >= (baseval + PARTNBR))) {
      SCOTCH_errorPrint ("main: invalid node partition");
      exit (EXIT_FAILURE);
    }
  }
  for (partnum = 0; partnum < PARTNBR; partnum ++) { /* Elements have no weights: 12 per part, give or take */
    if ((partcnttab[partnum] < (VELMNBR / PARTNBR) / 2) ||
        (partcnttab[partnum] > (VELMNBR / PARTNBR) * 2)) {
      SCOTCH_errorPrint ("main: part %ld has %ld elements out of %ld", (long) partnum, (long) partcnttab[partnum], (long) VELMNBR);
      exit (EXIT_FAILURE);
    }
  }
  if (objval <= 0) {                              /* Three non-empty parts of a connected mesh cut edges */
    SCOTCH_errorPrint ("main: invalid objective value (%ld)", (long) objval);
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
