/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a small halo mesh that has its nodes numbered
**  before its elements and one halo node, turns it into a mesh with
**  hmeshMesh(), and checks the mesh: either its vertex end array, or
**  its consistency with meshCheck(). With the nodes first, hmeshMesh()
**  turns every halo node into an element without nodes.
**
**  The halo mesh has nodes 0 to 3, of which 3 is a halo node, and the
**  elements 4 (nodes 0, 1, 3) and 5 (nodes 1, 2, 3).
**
**  usage: test_hmesh_mesh vend|check
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/graph.h"
#include "../libscotch/mesh.h"
#include "../libscotch/hmesh.h"

#define VELMNBR                     2
#define VNODNBR                     4
#define VNOHNBR                     3             /* Number of non-halo nodes */
#define EDGENBR                     12

static Gnum                 verttab[VNODNBR + VELMNBR + 1] = { 0, 1, 3, 4, 6, 9, 12 };
static Gnum                 edgetab[EDGENBR]               = { 4,  4, 5,  5,  4, 5,  0, 1, 3,  1, 2, 3 }; /* Halo node last in each element */
static Gnum                 vehdtab[VELMNBR]               = { 8, 11 }; /* End of the non-halo nodes of each element */

static const Gnum           vendchktab[VNODNBR + VELMNBR]  = { 1, 3, 4,  4,  8, 11 }; /* Non-halo nodes, empty element, elements */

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
  Hmesh               hmshdat;
  Mesh                meshdat;
  Gnum                vertnum;

  errorProg (argv[0]);

  if ((argc != 2) || ((strcmp (argv[1], "vend") != 0) && (strcmp (argv[1], "check") != 0))) {
    errorPrint ("usage: %s vend|check", argv[0]);
    exit (EXIT_FAILURE);
  }

  memSet (&hmshdat, 0, sizeof (Hmesh));
  hmshdat.m.flagval = MESHNONE;
  hmshdat.m.baseval = 0;
  hmshdat.m.velmnbr = VELMNBR;
  hmshdat.m.velmbas = VNODNBR;
  hmshdat.m.velmnnd = VNODNBR + VELMNBR;
  hmshdat.m.veisnbr = 0;
  hmshdat.m.vnodnbr = VNODNBR;
  hmshdat.m.vnodbas = 0;
  hmshdat.m.vnodnnd = VNODNBR;
  hmshdat.m.verttax = verttab;
  hmshdat.m.vendtax = verttab + 1;
  hmshdat.m.velosum = VELMNBR;
  hmshdat.m.vnlosum = VNODNBR;
  hmshdat.m.edgenbr = EDGENBR;
  hmshdat.m.edgetax = edgetab;
  hmshdat.m.degrmax = 3;
  hmshdat.vehdtax   = vehdtab - VNODNBR;
  hmshdat.veihnbr   = 0;
  hmshdat.vnohnbr   = VNOHNBR;
  hmshdat.vnohnnd   = VNOHNBR;
  hmshdat.vnhlsum   = VNOHNBR;
  hmshdat.enohnbr   = 8;

  if (hmeshCheck (&hmshdat) != 0) {
    errorPrint ("main: invalid halo mesh");
    exit (EXIT_FAILURE);
  }

  if (hmeshMesh (&hmshdat, &meshdat) != 0) {
    errorPrint ("main: cannot build mesh");
    exit (EXIT_FAILURE);
  }
  if ((meshdat.velmnbr != (VELMNBR + VNODNBR - VNOHNBR)) || /* The halo node is now an element */
      (meshdat.velmbas != VNOHNBR)                       ||
      (meshdat.vnodnbr != VNOHNBR)                       ||
      (meshdat.vnodbas != 0)) {
    errorPrint ("main: invalid mesh sizes");
    exit (EXIT_FAILURE);
  }

  if (strcmp (argv[1], "vend") == 0) {
    for (vertnum = 0; vertnum < (VNODNBR + VELMNBR); vertnum ++) {
      if (meshdat.vendtax[vertnum] != vendchktab[vertnum]) {
        errorPrint ("main: the arcs of vertex %ld end at %ld, not at %ld",
                    (long) vertnum, (long) meshdat.vendtax[vertnum], (long) vendchktab[vertnum]);
        exit (EXIT_FAILURE);
      }
    }
  }
  else {
    if (meshCheck (&meshdat) != 0) {
      errorPrint ("main: mesh is not consistent: it says %ld elements without nodes and an element load sum of %ld, and has %ld elements, one of them without nodes",
                  (long) meshdat.veisnbr, (long) meshdat.velosum, (long) meshdat.velmnbr);
      exit (EXIT_FAILURE);
    }
  }

  meshExit (&meshdat);

  exit (EXIT_SUCCESS);
}
