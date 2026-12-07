/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test orders the nodes of a mesh with the given ordering strategy
**  and checks that SCOTCH_meshOrder() either succeeds and yields a
**  permutation and its inverse, or reports an error.  With the argument
**  "fail", the caller states that the ordering has been made to fail (an
**  allocation of the ordering method is refused by a preloaded malloc()):
**  SCOTCH_meshOrder() must then return an error, not an ordering computed
**  from arrays that were never filled.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Mesh         meshdat;
  SCOTCH_Strat        stradat;
  FILE *              fileptr;
  SCOTCH_Num          velmnbr;
  SCOTCH_Num          vnodnbr;
  SCOTCH_Num          vnodnum;
  SCOTCH_Num *        permtab;
  SCOTCH_Num *        peritab;
  SCOTCH_Num *        rangtab;
  SCOTCH_Num *        treetab;
  SCOTCH_Num          cblknbr;
  int                 failflag;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (((argc != 3) && (argc != 4)) || ((argc == 4) && (strcmp (argv[3], "fail") != 0))) {
    SCOTCH_errorPrint ("usage: %s mesh_file ordering_strategy [fail]", argv[0]);
    exit (EXIT_FAILURE);
  }
  failflag = (argc == 4);

  if (SCOTCH_meshInit (&meshdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mesh");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshLoad (&meshdat, fileptr, 0) != 0) { /* Nodes are numbered from 0 */
    SCOTCH_errorPrint ("main: cannot load mesh");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  SCOTCH_meshSize (&meshdat, &velmnbr, &vnodnbr, NULL);

  if (((permtab = malloc (vnodnbr * sizeof (SCOTCH_Num))) == NULL) ||
      ((peritab = malloc (vnodnbr * sizeof (SCOTCH_Num))) == NULL) ||
      ((rangtab = malloc ((vnodnbr + 1) * sizeof (SCOTCH_Num))) == NULL) ||
      ((treetab = malloc (vnodnbr * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vnodnum = 0; vnodnum < vnodnbr; vnodnum ++) /* Whatever is left untouched is not a permutation */
    permtab[vnodnum] =
    peritab[vnodnum] = -1;

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratMeshOrder (&stradat, argv[2]) != 0) {
    SCOTCH_errorPrint ("main: cannot set strategy");
    exit (EXIT_FAILURE);
  }

  o = SCOTCH_meshOrder (&meshdat, &stradat, permtab, peritab, &cblknbr, rangtab, treetab);

  if (failflag) {
    if (o == 0) {
      SCOTCH_errorPrint ("main: SCOTCH_meshOrder returned 0 although the ordering method failed");
      exit (EXIT_FAILURE);
    }
  }
  else {
    if (o != 0) {
      SCOTCH_errorPrint ("main: cannot order mesh");
      exit (EXIT_FAILURE);
    }
    for (vnodnum = 0; vnodnum < vnodnbr; vnodnum ++) {
      if ((permtab[vnodnum] < 0) || (permtab[vnodnum] >= vnodnbr) ||
          (peritab[permtab[vnodnum]] != vnodnum)) {
        SCOTCH_errorPrint ("main: invalid permutation");
        exit (EXIT_FAILURE);
      }
    }
  }

  SCOTCH_stratExit (&stradat);
  SCOTCH_meshExit  (&meshdat);
  free (treetab);
  free (rangtab);
  free (peritab);
  free (permtab);

  exit (EXIT_SUCCESS);
}
