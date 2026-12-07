/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test makes each of the memory allocations of METIS_MeshToDual()
**  fail in turn, on the mesh of six triangles of test_libmetis_dual.c,
**  and checks that the routine then returns an error and leaves a null
**  pointer in xadj. A caller tells by this pointer that it has no array
**  to use nor to free: test_libmetis_dual.c does, and so must callers of
**  the Fortran interface, which has no return value.
**
**  The allocations are made to fail by the preloaded fishim.so, which
**  FI_FROM restricts to the ones of the routine itself.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"
#define SCOTCH_METIS_VERSION        5
#include "metis.h"                                /* Our "metis.h" file */
#include "../_common/fishim.h"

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
  SCOTCH_Num          ne = 6;
  SCOTCH_Num          nn = 7;
  SCOTCH_Num          ncommon = 1;
  SCOTCH_Num          baseval = 0;
  SCOTCH_Num          eptr[] = { 0, 3, 6, 9, 12, 15, 18 };
  SCOTCH_Num          eind[] = { 0, 1, 2, 0, 1, 5, 1, 5, 4, 1, 4, 6, 1, 6, 3, 1, 3, 2 };
  SCOTCH_Num *        xadj;
  SCOTCH_Num *        adjncy;
  SCOTCH_Num          dummytab[1];                /* What a caller that did not set its pointers may have in them */
  long                failnum;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (fiLoaded () == 0) {
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    exit (77);
  }

  for (failnum = 0; ; failnum ++) {
    xadj   =
    adjncy = dummytab;

    fiArm (failnum);
    o = METIS_MeshToDual (&ne, &nn, eptr, eind, &ncommon, &baseval, &xadj, &adjncy);
    if (fiDisarm () == 0) {                       /* No allocation left to fail */
      if ((o != METIS_OK) || (xadj == NULL) || (xadj == dummytab) || (adjncy == NULL) || (adjncy == dummytab)) {
        SCOTCH_errorPrint ("main: cannot build dual graph");
        exit (EXIT_FAILURE);
      }
      if ((xadj[0] != 0) || (xadj[ne] != 30)) {   /* Every triangle holds node 1: a complete graph */
        SCOTCH_errorPrint ("main: invalid vertex array");
        exit (EXIT_FAILURE);
      }
      free (xadj);
      free (adjncy);
      break;
    }

    if (o == METIS_OK) {
      SCOTCH_errorPrint ("main: failure of allocation %ld not reported", failnum);
      exit (EXIT_FAILURE);
    }
    if (xadj != NULL) {
      SCOTCH_errorPrint ("main: METIS_MeshToDual returned %d when allocation %ld failed, and xadj is not null%s",
                         o, failnum, (xadj != dummytab) ? ": it points to an array that the routine freed" : "");
      exit (EXIT_FAILURE);
    }
  }
  if (failnum != 2) {                             /* The two arrays handed to the caller */
    SCOTCH_errorPrint ("main: %ld allocations were made to fail", failnum);
    exit (77);
  }

  exit (EXIT_SUCCESS);
}
