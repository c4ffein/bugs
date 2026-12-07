/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads a valid type-0 decomposition-defined target
**  architecture file while making every memory allocation of
**  SCOTCH_archLoad() fail in turn, and checks that each failure is
**  reported: the loader reads the terminals, then has the decomposition
**  built from them, and must return the result of that building.
**
**  Usage: test_arch_deco_load_alloc target_file
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"
#include "../_common/fishim.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Arch         archdat;
  FILE *              fileptr;
  long                failnum;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s target_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (fiLoaded () == 0) {
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    exit (77);
  }

  for (failnum = 0; ; failnum ++) {
    if ((fileptr = fopen (argv[1], "r")) == NULL) {
      SCOTCH_errorPrint ("main: cannot open file");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_archInit (&archdat) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize architecture");
      exit (EXIT_FAILURE);
    }

    fiArm (failnum);
    o = SCOTCH_archLoad (&archdat, fileptr);
    if (fiDisarm () == 0) {                       /* No allocation left to fail */
      if (o != 0) {
        SCOTCH_errorPrint ("main: cannot load architecture");
        exit (EXIT_FAILURE);
      }
      SCOTCH_archExit (&archdat);
      fclose (fileptr);
      break;
    }
    if (o == 0) {
      SCOTCH_errorPrint ("main: failure of allocation %ld not reported", failnum);
      exit (EXIT_FAILURE);
    }

    fclose (fileptr);
  }
  if (failnum < 2) {                              /* The terminal arrays and the decomposition, at least */
    SCOTCH_errorPrint ("main: only %ld allocations were made to fail", failnum);
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
