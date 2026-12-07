/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls one of the target architecture building routines of
**  the library with parameters that are not valid, and checks that the
**  routine rejects them.
**
**  Usage: test_arch_build_reject free|keep tleaf levlnbr [size link]...
**         test_arch_build_reject free|keep ltleaf levlnbr [size link]... permnbr [perm]...
**         test_arch_build_reject free|keep hcub dimnnbr
**    free : the rejected architecture is then freed with
**           SCOTCH_archExit(), as a caller that frees all that it
**           initialized does: a routine that leaves freed arrays in the
**           architecture it rejects is for the sanitizers, or for the C
**           library, to catch
**    keep : it is not, as a caller that frees only what was built does
**
**  The levels and the permutation indices that are not given are those
**  of a binary tree with unit link costs and of the identity. For
**  "ltleaf", exactly levlnbr levels must be given.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define ARRAYSIZ                    32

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
  SCOTCH_Num          sizetab[ARRAYSIZ];
  SCOTCH_Num          linktab[ARRAYSIZ];
  SCOTCH_Num          permtab[ARRAYSIZ];
  SCOTCH_Num          levlnbr;
  SCOTCH_Num          levlnum;
  SCOTCH_Num          permnbr;
  SCOTCH_Num          permnum;
  int                 freeval;
  int                 argnum;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc < 4) ||
      ((strcmp (argv[1], "free") != 0) && (strcmp (argv[1], "keep") != 0))) {
    SCOTCH_errorPrint ("usage: %s free|keep tleaf|ltleaf|hcub parameters...", argv[0]);
    exit (EXIT_FAILURE);
  }
  freeval = (strcmp (argv[1], "free") == 0);

  for (levlnum = 0; levlnum < ARRAYSIZ; levlnum ++) {
    sizetab[levlnum] = 2;
    linktab[levlnum] = 1;
    permtab[levlnum] = levlnum;
  }

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }

  if (strcmp (argv[2], "hcub") == 0)
    o = SCOTCH_archHcub (&archdat, (SCOTCH_Num) atol (argv[3]));
  else if ((strcmp (argv[2], "tleaf")  == 0) ||
           (strcmp (argv[2], "ltleaf") == 0)) {
    levlnbr = (SCOTCH_Num) atol (argv[3]);
    argnum  = 4;
    for (levlnum = 0; (levlnum < ARRAYSIZ) && ((argnum + 1) < argc) &&
                      ((argv[2][0] == 't') || (levlnum < levlnbr)); levlnum ++) {
      sizetab[levlnum] = (SCOTCH_Num) atol (argv[argnum ++]);
      linktab[levlnum] = (SCOTCH_Num) atol (argv[argnum ++]);
    }

    if (argv[2][0] == 't')
      o = SCOTCH_archTleaf (&archdat, levlnbr, sizetab, linktab);
    else {
      if ((levlnum != levlnbr) || (argnum >= argc)) {
        SCOTCH_errorPrint ("main: invalid labeled tree-leaf parameters");
        exit (EXIT_FAILURE);
      }
      permnbr = (SCOTCH_Num) atol (argv[argnum ++]);
      for (permnum = 0; (permnum < ARRAYSIZ) && (argnum < argc); permnum ++)
        permtab[permnum] = (SCOTCH_Num) atol (argv[argnum ++]);

      o = SCOTCH_archLtleaf (&archdat, levlnbr, sizetab, linktab, permnbr, permtab);
    }
  }
  else {
    SCOTCH_errorPrint ("main: invalid architecture type");
    exit (EXIT_FAILURE);
  }

  if (o == 0) {
    SCOTCH_errorPrint ("main: invalid architecture parameters accepted");
    exit (EXIT_FAILURE);
  }

  if (freeval != 0)
    SCOTCH_archExit (&archdat);

  exit (EXIT_SUCCESS);
}
