/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test makes every memory allocation of SCOTCH_archLtleaf() fail
**  in turn, on a valid labeled tree-leaf architecture, and checks that
**  each failure is reported. Run with LeakSanitizer, it also checks that
**  a failed SCOTCH_archLtleaf() leaves nothing allocated.
**
**  Usage: test_arch_ltleaf_alloc free|keep
**    free : after a failure, the architecture is freed with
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

/* The prototype that "scotch.h" lacks up to
** version 7.0.18, at least.
*/

int                         SCOTCH_archLtleaf   (SCOTCH_Arch * const, const SCOTCH_Num, const SCOTCH_Num * const, const SCOTCH_Num * const, const SCOTCH_Num, const SCOTCH_Num * const);

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Arch         archdat;
  SCOTCH_Num          sizetab[2] = { 2, 4 };      /* Two subtrees of four leaves each */
  SCOTCH_Num          linktab[2] = { 3, 1 };
  SCOTCH_Num          permtab[8] = { 0, 2, 4, 6, 1, 3, 5, 7 };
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

  for (failnum = 0; ; failnum ++) {
    if (SCOTCH_archInit (&archdat) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize architecture");
      exit (EXIT_FAILURE);
    }

    fiArm (failnum);
    o = SCOTCH_archLtleaf (&archdat, 2, sizetab, linktab, 8, permtab);
    if (fiDisarm () == 0) {                       /* No allocation left to fail */
      if ((o != 0) || (SCOTCH_archSize (&archdat) != 8)) {
        SCOTCH_errorPrint ("main: cannot build labeled tree-leaf architecture");
        exit (EXIT_FAILURE);
      }
      SCOTCH_archExit (&archdat);
      break;
    }
    if (o == 0) {
      SCOTCH_errorPrint ("main: failure of allocation %ld not reported", failnum);
      exit (EXIT_FAILURE);
    }

    if (freeval != 0)
      SCOTCH_archExit (&archdat);
  }
  if (failnum < 2) {                              /* The tree part and the permutation, at least */
    SCOTCH_errorPrint ("main: only %ld allocations were made to fail", failnum);
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
