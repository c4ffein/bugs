/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test orders the three nodes of a small mesh (two elements in a
**  row) with hmeshOrderGp(), the Gibbs-Poole-Stockmeyer method, called
**  on a halo mesh the way SCOTCH_meshOrderComputeList() builds it.
**
**  The node vertices of the mesh carry their numbers in the ordering.
**  With the argument "valid", these numbers are 0, 1 and 2: the routine
**  must succeed and fill the inverse permutation with them.  With the
**  argument "invalid", the last number is 3, which is not a node of an
**  ordering of three nodes: a library compiled with SCOTCH_DEBUG_ORDER2
**  detects it and the routine must fail.  In both cases, all the memory
**  that the routine allocated must have been freed when it returns:
**  this is for a leak checker to tell.
**
**  A library that is not compiled with SCOTCH_DEBUG_ORDER2 does not
**  check the numbers: the "invalid" case then ends with exit code 77.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/graph.h"
#include "../libscotch/order.h"
#include "../libscotch/mesh.h"
#include "../libscotch/hmesh.h"
#include "../libscotch/hmesh_order_gp.h"

#include "scotch.h"

#define VELMNBR                     2
#define VNODNBR                     3
#define EDGENBR                     8

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Mesh         meshdat;
  Hmesh               hmshdat;
  Order               ordedat;
  HmeshOrderGpParam   paradat;
  Gnum                peritab[VNODNBR];
  Gnum                vnumtab[VNODNBR] = { 0, 1, 2 };
  int                 flagtab[VNODNBR];
  Gnum                vnodnum;
  int                 failflag;
  int                 o;

  const SCOTCH_Num    verttab[VELMNBR + VNODNBR + 1] = { 0, 2, 4, 5, 7, 8 }; /* Elements are vertices 0 and 1, nodes are vertices 2 to 4 */
  const SCOTCH_Num    edgetab[EDGENBR] = { 2, 3, 3, 4, 0, 0, 1, 1 };

  SCOTCH_errorProg (argv[0]);

  if ((argc != 2) || ((strcmp (argv[1], "valid") != 0) && (strcmp (argv[1], "invalid") != 0))) {
    SCOTCH_errorPrint ("usage: %s valid|invalid", argv[0]);
    exit (EXIT_FAILURE);
  }
  failflag = (strcmp (argv[1], "invalid") == 0);
  if (failflag)
    vnumtab[VNODNBR - 1] = VNODNBR;               /* Not a node of the ordering */

  if (SCOTCH_meshInit (&meshdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mesh");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshBuild (&meshdat, 0, VELMNBR, VELMNBR, VNODNBR, verttab, NULL, NULL, NULL, NULL, EDGENBR, edgetab) != 0) {
    SCOTCH_errorPrint ("main: cannot build mesh");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshCheck (&meshdat) != 0) {
    SCOTCH_errorPrint ("main: invalid mesh");
    exit (EXIT_FAILURE);
  }

  memCpy (&hmshdat.m, (Mesh *) (void *) &meshdat, sizeof (Mesh)); /* Halo mesh without halo, as in library_mesh_order.c */
  hmshdat.m.flagval &= ~MESHFREETABS;
  hmshdat.m.vnumtax  = vnumtab - hmshdat.m.vnodbas; /* Numbers of the node vertices in the ordering */
  hmshdat.vehdtax    = hmshdat.m.vendtax;
  hmshdat.veihnbr    = 0;
  hmshdat.vnohnbr    = hmshdat.m.vnodnbr;
  hmshdat.vnohnnd    = hmshdat.m.vnodnnd;
  hmshdat.vnhlsum    = hmshdat.m.vnlosum;
  hmshdat.enohnbr    = hmshdat.m.edgenbr;
  hmshdat.levlnum    = 0;
  hmshdat.contptr    = NULL;

  if (orderInit (&ordedat, 0, VNODNBR, peritab) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize ordering");
    exit (EXIT_FAILURE);
  }
  memSet (peritab, ~0, VNODNBR * sizeof (Gnum));

  paradat.passnbr = 3;
  o = hmeshOrderGp (&hmshdat, &ordedat, 0, &ordedat.rootdat, &paradat);

  orderExit       (&ordedat);
  SCOTCH_meshExit (&meshdat);

  if (failflag) {
    if (o == 0) {
      SCOTCH_errorPrint ("main: node number out of the ordering not detected (no SCOTCH_DEBUG_ORDER2 in this library)");
      exit (77);                                  /* Cannot be tested with this library */
    }
  }
  else {
    if (o != 0) {
      SCOTCH_errorPrint ("main: cannot order mesh");
      exit (EXIT_FAILURE);
    }
    memSet (flagtab, 0, VNODNBR * sizeof (int));
    for (vnodnum = 0; vnodnum < VNODNBR; vnodnum ++) {
      if ((peritab[vnodnum] < 0) || (peritab[vnodnum] >= VNODNBR) || (flagtab[peritab[vnodnum]] ++ != 0)) {
        SCOTCH_errorPrint ("main: invalid inverse permutation");
        exit (EXIT_FAILURE);
      }
    }
  }

  exit (EXIT_SUCCESS);
}
