/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test orders the nodes of a mesh with the ordering strategy
**  given on the command line and checks that the result is an
**  ordering: a permutation of the nodes and its inverse. When a
**  reference strategy is given, it also checks that the ordering is
**  the one that the reference strategy yields, which is how a
**  conditional strategy is seen to take the branch it must take.
**
**  Usage: test_mesh_order_strat mesh_file strategy [reference_strategy]
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

/* This routine orders the mesh with the given
** strategy and checks the permutation and the
** inverse permutation that it gets. The arrays
** are zeroed beforehand, so that an ordering
** that was not computed is not a permutation.
*/

static
void
meshOrder (
SCOTCH_Mesh * const         meshptr,
const char * const          stratptr,
const SCOTCH_Num            baseval,
const SCOTCH_Num            vnodnbr,
SCOTCH_Num * const          permtab,
SCOTCH_Num * const          peritab)
{
  SCOTCH_Strat        stradat;
  SCOTCH_Num          vnodnum;

  if ((SCOTCH_stratInit (&stradat) != 0) ||
      (SCOTCH_stratMeshOrder (&stradat, stratptr) != 0)) {
    SCOTCH_errorPrint ("main: cannot build ordering strategy \"%s\"", stratptr);
    exit (EXIT_FAILURE);
  }

  memset (permtab, 0, vnodnbr * sizeof (SCOTCH_Num));
  memset (peritab, 0, vnodnbr * sizeof (SCOTCH_Num));
  SCOTCH_randomReset ();
  if (SCOTCH_meshOrder (meshptr, &stradat, permtab, peritab, NULL, NULL, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot order mesh with strategy \"%s\"", stratptr);
    exit (EXIT_FAILURE);
  }
  SCOTCH_stratExit (&stradat);

  for (vnodnum = 0; vnodnum < vnodnbr; vnodnum ++) {
    SCOTCH_Num          permval;

    permval = permtab[vnodnum];
    if ((permval < baseval) || (permval >= (baseval + vnodnbr)) ||
        (peritab[permval - baseval] != (vnodnum + baseval))) {
      SCOTCH_errorPrint ("main: strategy \"%s\" does not yield a permutation (index of node %ld is %ld)",
                         stratptr, (long) (vnodnum + baseval), (long) permval);
      exit (EXIT_FAILURE);
    }
  }
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Mesh         meshdat;
  SCOTCH_Num          velmbas;
  SCOTCH_Num          vnodbas;
  SCOTCH_Num          baseval;
  SCOTCH_Num          vnodnbr;
  SCOTCH_Num          vnodnum;
  SCOTCH_Num *        permtab;
  SCOTCH_Num *        peritab;
  SCOTCH_Num *        preftab;
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 3) && (argc != 4)) {
    SCOTCH_errorPrint ("usage: %s mesh_file strategy [reference_strategy]", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_meshInit (&meshdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mesh");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_meshLoad (&meshdat, fileptr, -1) != 0) {
    SCOTCH_errorPrint ("main: cannot load mesh");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);
  SCOTCH_meshData (&meshdat, &velmbas, &vnodbas, NULL, &vnodnbr, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
  baseval = (velmbas < vnodbas) ? velmbas : vnodbas; /* Nodes are ordered from the base value of the mesh */

  permtab = malloc (vnodnbr * sizeof (SCOTCH_Num));
  peritab = malloc (vnodnbr * sizeof (SCOTCH_Num));
  preftab = malloc (vnodnbr * sizeof (SCOTCH_Num));
  if ((permtab == NULL) || (peritab == NULL) || (preftab == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  if (argc == 4) {                                /* Ordering of reference */
    meshOrder (&meshdat, argv[3], baseval, vnodnbr, preftab, peritab);
  }
  meshOrder (&meshdat, argv[2], baseval, vnodnbr, permtab, peritab);

  if (argc == 4) {
    for (vnodnum = 0; vnodnum < vnodnbr; vnodnum ++) {
      if (permtab[vnodnum] != preftab[vnodnum]) {
        SCOTCH_errorPrint ("main: strategy \"%s\" does not yield the ordering of strategy \"%s\" (index of node %ld is %ld, not %ld)",
                           argv[2], argv[3], (long) (vnodnum + baseval), (long) permtab[vnodnum], (long) preftab[vnodnum]);
        exit (EXIT_FAILURE);
      }
    }
  }

  free (preftab);
  free (peritab);
  free (permtab);
  SCOTCH_meshExit (&meshdat);

  exit (EXIT_SUCCESS);
}
