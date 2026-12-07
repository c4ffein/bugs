/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test makes every memory allocation of SCOTCH_archSub() fail in
**  turn, on a sub-architecture of a two-dimensional mesh, and checks
**  that each failure is reported. Run with LeakSanitizer, it also
**  checks that a failed SCOTCH_archSub() leaves nothing allocated.
**
**  Usage: test_arch_sub_alloc free|keep
**    free : after a failure, the sub-architecture is freed with
**           SCOTCH_archExit(), as a caller that frees all that it
**           initialized does
**    keep : after a failure, it is not, as a caller that frees only
**           what was built does
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"
#include "../_common/fishim.h"

#define MESHDIM                     8
#define VNUMNBR                     24

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Arch         orgarchdat;
  SCOTCH_Arch         subarchdat;
  SCOTCH_Num          vnumtab[VNUMNBR];
  SCOTCH_Num          vnumnum;
  long                failnum;
  int                 freeval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 2) ||
      ((strcmp (argv[1], "free") != 0) && (strcmp (argv[1], "keep") != 0))) {
    SCOTCH_errorPrint ("usage: %s free|keep", argv[0]);
    exit (EXIT_FAILURE);
  }
  freeval = (strcmp (argv[1], "free") == 0);

  if (fiLoaded () == 0) {
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    exit (77);
  }

  for (vnumnum = 0; vnumnum < VNUMNBR; vnumnum ++) /* Terminals spread over the mesh */
    vnumtab[vnumnum] = (vnumnum * 37) % (MESHDIM * MESHDIM);

  for (failnum = 0; ; failnum ++) {
    if ((SCOTCH_archInit (&orgarchdat) != 0) ||
        (SCOTCH_archInit (&subarchdat) != 0)) {
      SCOTCH_errorPrint ("main: cannot initialize architectures");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_archMesh2 (&orgarchdat, MESHDIM, MESHDIM) != 0) {
      SCOTCH_errorPrint ("main: cannot create mesh architecture");
      exit (EXIT_FAILURE);
    }

    fiArm (failnum);
    o = SCOTCH_archSub (&subarchdat, &orgarchdat, VNUMNBR, vnumtab);
    if (fiDisarm () == 0) {                       /* No allocation left to fail */
      if (o != 0) {
        SCOTCH_errorPrint ("main: cannot create sub-architecture");
        exit (EXIT_FAILURE);
      }
      SCOTCH_archExit (&subarchdat);
      SCOTCH_archExit (&orgarchdat);
      break;
    }
    if (o == 0) {
      SCOTCH_errorPrint ("main: failure of allocation %ld not reported", failnum);
      exit (EXIT_FAILURE);
    }

    if (freeval != 0)
      SCOTCH_archExit (&subarchdat);
    SCOTCH_archExit (&orgarchdat);
  }
  if (failnum < 3) {                              /* The two arrays and one coarser level, at least */
    SCOTCH_errorPrint ("main: only %ld allocations were made to fail", failnum);
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
