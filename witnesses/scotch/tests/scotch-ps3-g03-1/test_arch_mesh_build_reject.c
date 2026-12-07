/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls one of the mesh and torus architecture building
**  routines of the library with dimensions that are not valid, either
**  because one of them is smaller than one or because their product
**  does not fit in a SCOTCH_Num, and checks that the routine rejects
**  them.
**
**  Usage: test_arch_mesh_build_reject mesh2|mesh3|meshX|torus2|torus3|torusX [dimension]...
**
**  "meshX" and "torusX" are given as many dimensions as there are on
**  the command line, which may be none. So that the same product does
**  not fit whatever the size of SCOTCH_Num (N bits), a dimension
**  written "@<k>" is k times 2^(N/2-2): @5 times @4, and @2 times @2
**  times 5, wrap to 2^(N-2), which is positive and not smaller than
**  any of the factors.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define DIMNMAX                     5

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Arch         archdat;
  SCOTCH_Num          dimntab[DIMNMAX];
  SCOTCH_Num          dimnnbr;
  SCOTCH_Num          dimnnum;
  SCOTCH_Num          unitval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc < 2) || (argc > (2 + DIMNMAX))) {
    SCOTCH_errorPrint ("usage: %s mesh2|mesh3|meshX|torus2|torus3|torusX [dimension]...", argv[0]);
    exit (EXIT_FAILURE);
  }

  unitval = ((SCOTCH_Num) 1) << ((sizeof (SCOTCH_Num) * 4) - 2);
  dimnnbr = (SCOTCH_Num) (argc - 2);
  for (dimnnum = 0; dimnnum < DIMNMAX; dimnnum ++)
    dimntab[dimnnum] = 1;
  for (dimnnum = 0; dimnnum < dimnnbr; dimnnum ++)
    dimntab[dimnnum] = (argv[dimnnum + 2][0] != '@')
                       ? (SCOTCH_Num) atoll (argv[dimnnum + 2])
                       : (SCOTCH_Num) atoll (argv[dimnnum + 2] + 1) * unitval;

  if (((argv[1][strlen (argv[1]) - 1] == '2') && (dimnnbr != 2)) ||
      ((argv[1][strlen (argv[1]) - 1] == '3') && (dimnnbr != 3))) {
    SCOTCH_errorPrint ("main: invalid number of dimensions");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }

  if (strcmp (argv[1], "mesh2") == 0)
    o = SCOTCH_archMesh2 (&archdat, dimntab[0], dimntab[1]);
  else if (strcmp (argv[1], "mesh3") == 0)
    o = SCOTCH_archMesh3 (&archdat, dimntab[0], dimntab[1], dimntab[2]);
  else if (strcmp (argv[1], "meshX") == 0)
    o = SCOTCH_archMeshX (&archdat, dimnnbr, dimntab);
  else if (strcmp (argv[1], "torus2") == 0)
    o = SCOTCH_archTorus2 (&archdat, dimntab[0], dimntab[1]);
  else if (strcmp (argv[1], "torus3") == 0)
    o = SCOTCH_archTorus3 (&archdat, dimntab[0], dimntab[1], dimntab[2]);
  else if (strcmp (argv[1], "torusX") == 0)
    o = SCOTCH_archTorusX (&archdat, dimnnbr, dimntab);
  else {
    SCOTCH_errorPrint ("main: invalid architecture type");
    exit (EXIT_FAILURE);
  }

  if (o == 0) {
    SCOTCH_errorPrint ("main: invalid %s dimensions accepted (%ld dimensions: %lld, %lld, %lld...)", argv[1], (long) dimnnbr,
                       (long long) dimntab[0], (long long) dimntab[1], (long long) dimntab[2]);
    exit (EXIT_FAILURE);
  }
  SCOTCH_archExit (&archdat);

  exit (EXIT_SUCCESS);
}
