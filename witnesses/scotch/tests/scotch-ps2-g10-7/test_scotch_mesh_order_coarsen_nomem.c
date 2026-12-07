/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test orders a grid mesh of quadrangles by nested dissection,
**  with the strategy given on the command line.  It is meant to be run
**  with one memory re-allocation of the library made to fail (see
**  failrealloc.c): the ordering routine must then either report the
**  error or, if it can do without the re-allocation, compute a valid
**  ordering.  It must not go on with a mesh the arrays of which are
**  missing.
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define GRIDSIZ             12                    /* Number of elements per dimension */
#define ELEMNBR             (GRIDSIZ * GRIDSIZ)
#define NODENBR             ((GRIDSIZ + 1) * (GRIDSIZ + 1))
#define EDGENBR             (8 * ELEMNBR)         /* Four nodes per element, both ways */

static SCOTCH_Num           verttab[ELEMNBR + NODENBR + 1];
static SCOTCH_Num           edgetab[EDGENBR];
static SCOTCH_Num           permtab[NODENBR];
static SCOTCH_Num           peritab[NODENBR];
static SCOTCH_Num           rangtab[NODENBR + 1];
static SCOTCH_Num           treetab[NODENBR];

/* This routine fills the adjacency arrays of the
** grid mesh. Elements are numbered first, from 0.
*/

static
void
gridBuild (void)
{
  SCOTCH_Num          velmnum;
  SCOTCH_Num          vnodnum;
  SCOTCH_Num          edgenum;
  int                 i;

  for (velmnum = 0, edgenum = 0; velmnum < ELEMNBR; velmnum ++) { /* Element (y,x) has nodes (y,x), (y,x+1), (y+1,x), (y+1,x+1) */
    SCOTCH_Num          vnodbas;

    vnodbas = ELEMNBR + (velmnum / GRIDSIZ) * (GRIDSIZ + 1) + (velmnum % GRIDSIZ);
    verttab[velmnum]   = edgenum;
    edgetab[edgenum ++] = vnodbas;
    edgetab[edgenum ++] = vnodbas + 1;
    edgetab[edgenum ++] = vnodbas + (GRIDSIZ + 1);
    edgetab[edgenum ++] = vnodbas + (GRIDSIZ + 1) + 1;
  }
  for (vnodnum = 0; vnodnum < NODENBR; vnodnum ++) { /* Node (y,x) belongs to elements (y-1,x-1), (y-1,x), (y,x-1), (y,x) */
    SCOTCH_Num          y;
    SCOTCH_Num          x;

    y = vnodnum / (GRIDSIZ + 1);
    x = vnodnum % (GRIDSIZ + 1);
    verttab[ELEMNBR + vnodnum] = edgenum;
    for (i = 0; i < 4; i ++) {
      SCOTCH_Num          yelm;
      SCOTCH_Num          xelm;

      yelm = y - 1 + (i / 2);
      xelm = x - 1 + (i % 2);
      if ((yelm >= 0) && (yelm < GRIDSIZ) && (xelm >= 0) && (xelm < GRIDSIZ))
        edgetab[edgenum ++] = yelm * GRIDSIZ + xelm;
    }
  }
  verttab[ELEMNBR + NODENBR] = edgenum;
}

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
  SCOTCH_Mesh         meshdat;
  SCOTCH_Ordering     ordedat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          cblknbr;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s mesh_ordering_strategy", argv[0]);
    exit (EXIT_FAILURE);
  }

  gridBuild ();

  if (SCOTCH_meshInit (&meshdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mesh");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshBuild (&meshdat, 0, ELEMNBR, ELEMNBR, NODENBR, verttab, NULL, NULL, NULL, NULL, EDGENBR, edgetab) != 0) {
    SCOTCH_errorPrint ("main: cannot build mesh");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshCheck (&meshdat) != 0) {
    SCOTCH_errorPrint ("main: invalid mesh");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratMeshOrder (&stradat, argv[1]) != 0) {
    SCOTCH_errorPrint ("main: cannot build strategy");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_meshOrderInit (&meshdat, &ordedat, permtab, peritab, &cblknbr, rangtab, treetab) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize ordering");
    exit (EXIT_FAILURE);
  }

  o = SCOTCH_meshOrderCompute (&meshdat, &ordedat, &stradat);
  if ((o == 0) &&                                 /* An ordering that is said to be computed must be valid */
      (SCOTCH_meshOrderCheck (&meshdat, &ordedat) != 0)) {
    SCOTCH_errorPrint ("main: invalid ordering returned as valid");
    exit (EXIT_FAILURE);
  }

  SCOTCH_meshOrderExit (&meshdat, &ordedat);
  SCOTCH_stratExit     (&stradat);
  SCOTCH_meshExit      (&meshdat);

  exit (EXIT_SUCCESS);
}
