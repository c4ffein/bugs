/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test orders a compressible mesh with a strategy that cannot
**  succeed on the compressed mesh: the nested dissection of the
**  compressed mesh ends on a block splitting method the minimum block
**  size of which is not valid.  SCOTCH_meshOrder() must report the
**  error and release all the memory it allocated, including the column
**  block tree that the nested dissection of the compressed mesh had
**  started to build.  The leak, if any, is for the memory checker to
**  catch when the program ends.
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define ELEMNBR             16                    /* Number of elements of the chain       */
#define NODENBR             (2 * (ELEMNBR - 1))   /* Two twin nodes between neighbors      */
#define EDGENBR             (4 * NODENBR)         /* Every node belongs to two elements    */

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Mesh         meshdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          verttab[ELEMNBR + NODENBR + 1];
  SCOTCH_Num          edgetab[EDGENBR];
  SCOTCH_Num          permtab[NODENBR];
  SCOTCH_Num          peritab[NODENBR];
  SCOTCH_Num          cblknbr;
  SCOTCH_Num          velmnum;
  SCOTCH_Num          vnodnum;
  SCOTCH_Num          edgenum;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s mesh_ordering_strategy", argv[0]);
    exit (EXIT_FAILURE);
  }

  for (velmnum = 0, edgenum = 0; velmnum < ELEMNBR; velmnum ++) { /* Elements come first; element i owns the node pairs (i-1) and i */
    verttab[velmnum] = edgenum;
    if (velmnum > 0) {
      edgetab[edgenum ++] = ELEMNBR + 2 * (velmnum - 1);
      edgetab[edgenum ++] = ELEMNBR + 2 * (velmnum - 1) + 1;
    }
    if (velmnum < (ELEMNBR - 1)) {
      edgetab[edgenum ++] = ELEMNBR + 2 * velmnum;
      edgetab[edgenum ++] = ELEMNBR + 2 * velmnum + 1;
    }
  }
  for (vnodnum = 0; vnodnum < NODENBR; vnodnum ++) { /* Both nodes of pair i belong to elements i and (i+1): they are twins */
    verttab[ELEMNBR + vnodnum] = edgenum;
    edgetab[edgenum ++] = vnodnum / 2;
    edgetab[edgenum ++] = vnodnum / 2 + 1;
  }
  verttab[ELEMNBR + NODENBR] = edgenum;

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

  o = SCOTCH_meshOrder (&meshdat, &stradat, permtab, peritab, &cblknbr, NULL, NULL);

  SCOTCH_stratExit (&stradat);
  SCOTCH_meshExit  (&meshdat);

  if (o == 0) {
    SCOTCH_errorPrint ("main: ordering with an invalid block size succeeded");
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
