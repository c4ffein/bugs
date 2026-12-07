/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test makes every memory allocation of meshInduceSepa() fail in
**  turn, on the mesh of a path of elements with two nodes each, the
**  middle node of which is the separator, and checks that each failure
**  is reported. Run with LeakSanitizer, it also checks that a failed
**  meshInduceSepa() leaves nothing allocated: its callers do not free
**  a separator mesh that was not built.
**
**  Usage: test_mesh_induce_sepa_alloc
*/

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/graph.h"
#include "../libscotch/mesh.h"

#include "scotch.h"
#include "../_common/fishim.h"

#define VELMNBR                     8             /* Number of elements of the path */
#define VNODNBR                     (VELMNBR + 1)
#define BASEVAL                     1

int
main (
int                 argc,
char *              argv[])
{
  Mesh                orgmeshdat;
  Mesh                indmeshdat;
  Gnum                verttab[VELMNBR + VNODNBR + 1];
  Gnum                edgetab[4 * VELMNBR];
  GraphPart           parttab[VELMNBR + VNODNBR];
  Gnum                sepatab[1];
  Gnum                velmnum;
  Gnum                vnodnum;
  Gnum                edgenum;
  long                failnum;
  int                 o;

  errorProg (argv[0]);

  if (argc != 1) {
    errorPrint ("usage: %s", argv[0]);
    exit       (EXIT_FAILURE);
  }

  if (fiLoaded () == 0) {
    errorPrint ("main: allocation-failure shim not loaded");
    exit       (77);
  }

  edgenum = BASEVAL;                              /* Elements are numbered first */
  for (velmnum = 0; velmnum < VELMNBR; velmnum ++) { /* Element i holds nodes i and i+1 */
    verttab[velmnum] = edgenum;
    edgetab[edgenum ++ - BASEVAL] = VELMNBR + velmnum + BASEVAL;
    edgetab[edgenum ++ - BASEVAL] = VELMNBR + velmnum + 1 + BASEVAL;
  }
  for (vnodnum = 0; vnodnum < VNODNBR; vnodnum ++) {
    verttab[VELMNBR + vnodnum] = edgenum;
    if (vnodnum > 0)
      edgetab[edgenum ++ - BASEVAL] = vnodnum - 1 + BASEVAL;
    if (vnodnum < VELMNBR)
      edgetab[edgenum ++ - BASEVAL] = vnodnum + BASEVAL;
  }
  verttab[VELMNBR + VNODNBR] = edgenum;

  memSet (&orgmeshdat, 0, sizeof (Mesh));
  orgmeshdat.flagval = MESHNONE;
  orgmeshdat.baseval = BASEVAL;
  orgmeshdat.velmnbr = VELMNBR;
  orgmeshdat.velmbas = BASEVAL;
  orgmeshdat.velmnnd = VELMNBR + BASEVAL;
  orgmeshdat.vnodnbr = VNODNBR;
  orgmeshdat.vnodbas = VELMNBR + BASEVAL;
  orgmeshdat.vnodnnd = VELMNBR + VNODNBR + BASEVAL;
  orgmeshdat.verttax = verttab - BASEVAL;
  orgmeshdat.vendtax = verttab - BASEVAL + 1;
  orgmeshdat.velosum = VELMNBR;
  orgmeshdat.vnlosum = VNODNBR;
  orgmeshdat.edgenbr = edgenum - BASEVAL;
  orgmeshdat.edgetax = edgetab - BASEVAL;
  orgmeshdat.degrmax = 2;
  if (meshCheck (&orgmeshdat) != 0) {
    errorPrint ("main: invalid mesh");
    exit       (EXIT_FAILURE);
  }

  for (velmnum = 0; velmnum < VELMNBR; velmnum ++) /* Middle node separates the two halves of the path */
    parttab[velmnum] = (velmnum < (VELMNBR / 2)) ? 0 : 1;
  for (vnodnum = 0; vnodnum < VNODNBR; vnodnum ++)
    parttab[VELMNBR + vnodnum] = (vnodnum < (VELMNBR / 2)) ? 0 : (vnodnum > (VELMNBR / 2)) ? 1 : 2;
  sepatab[0] = VELMNBR + (VELMNBR / 2) + BASEVAL;

  for (failnum = 0; ; failnum ++) {
    fiArm (failnum);
    o = meshInduceSepa (&orgmeshdat, parttab - BASEVAL, 1, sepatab, &indmeshdat);
    if (fiDisarm () == 0) {                       /* No allocation left to fail */
      if (o != 0) {
        errorPrint ("main: cannot build separator mesh");
        exit       (EXIT_FAILURE);
      }
      if (indmeshdat.vnodnbr != 1) {
        errorPrint ("main: invalid separator mesh");
        exit       (EXIT_FAILURE);
      }
      meshExit (&indmeshdat);
      break;
    }
    if (o == 0) {
      errorPrint ("main: failure of allocation %ld not reported", failnum);
      exit       (EXIT_FAILURE);
    }
  }
  if (failnum < 3) {                              /* The bit array and the two array groups, at least */
    errorPrint ("main: only %ld allocations were made to fail", failnum);
    exit       (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
