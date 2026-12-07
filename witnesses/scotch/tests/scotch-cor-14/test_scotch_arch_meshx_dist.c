/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a mesh architecture of any dimension with
**  SCOTCH_archMeshX() and checks the distance that
**  SCOTCH_archDomDist() gives for every pair of terminal domains: in
**  a mesh, which has no wrap-around links, it is the sum over the
**  dimensions of the differences of the coordinates of the two
**  processors.
**
**  usage: test_scotch_arch_meshx_dist size_of_dimension_1 [size_of_dimension_2 ...]
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define DIMNMAX                     5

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
  SCOTCH_Arch         archdat;
  SCOTCH_ArchDom      domndat[2];
  SCOTCH_Num          dimntab[DIMNMAX];
  SCOTCH_Num          dimnnbr;
  SCOTCH_Num          dimnnum;
  SCOTCH_Num          termnbr;
  SCOTCH_Num          termnum[2];

  SCOTCH_errorProg (argv[0]);

  if ((argc < 2) || (argc > (DIMNMAX + 1))) {
    SCOTCH_errorPrint ("usage: %s size_of_dimension_1 [size_of_dimension_2 ...]", argv[0]);
    exit (EXIT_FAILURE);
  }
  dimnnbr = (SCOTCH_Num) (argc - 1);
  for (dimnnum = 0, termnbr = 1; dimnnum < dimnnbr; dimnnum ++) {
    dimntab[dimnnum] = (SCOTCH_Num) atol (argv[dimnnum + 1]);
    termnbr *= dimntab[dimnnum];
  }

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archMeshX (&archdat, dimnnbr, dimntab) != 0) {
    SCOTCH_errorPrint ("main: cannot build architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archSize (&archdat) != termnbr) {
    SCOTCH_errorPrint ("main: invalid architecture size");
    exit (EXIT_FAILURE);
  }

  for (termnum[0] = 0; termnum[0] < termnbr; termnum[0] ++) {
    for (termnum[1] = 0; termnum[1] < termnbr; termnum[1] ++) {
      SCOTCH_Num          termtmp[2];
      SCOTCH_Num          distval;                /* Distance given by the architecture                     */
      SCOTCH_Num          distwnt;                /* Sum of the coordinate differences of the two terminals */

      if ((SCOTCH_archDomTerm (&archdat, &domndat[0], termnum[0]) != 0) ||
          (SCOTCH_archDomTerm (&archdat, &domndat[1], termnum[1]) != 0)) {
        SCOTCH_errorPrint ("main: cannot get terminal domains");
        exit (EXIT_FAILURE);
      }
      distval = SCOTCH_archDomDist (&archdat, &domndat[0], &domndat[1]);

      termtmp[0] = termnum[0];                    /* Terminals are numbered along first dimension first */
      termtmp[1] = termnum[1];
      for (dimnnum = 0, distwnt = 0; dimnnum < dimnnbr; dimnnum ++) {
        SCOTCH_Num          coorval[2];

        coorval[0]  = termtmp[0] % dimntab[dimnnum];
        coorval[1]  = termtmp[1] % dimntab[dimnnum];
        termtmp[0] /= dimntab[dimnnum];
        termtmp[1] /= dimntab[dimnnum];
        distwnt    += (coorval[0] > coorval[1]) ? (coorval[0] - coorval[1]) : (coorval[1] - coorval[0]);
      }

      if (distval != distwnt) {
        SCOTCH_errorPrint ("main: distance between terminals %ld and %ld of the mesh is %ld, should be %ld",
                           (long) termnum[0], (long) termnum[1], (long) distval, (long) distwnt);
        exit (EXIT_FAILURE);
      }
    }
  }

  SCOTCH_archExit (&archdat);

  exit (EXIT_SUCCESS);
}
