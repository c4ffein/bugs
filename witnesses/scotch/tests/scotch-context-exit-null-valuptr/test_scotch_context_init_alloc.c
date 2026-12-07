/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test makes every memory allocation of SCOTCH_contextInit() fail
**  in turn, and checks that each failure is reported and that the
**  context can then be given to SCOTCH_contextExit(), as a caller that
**  frees all that it initialized does.
**
**  Usage: test_scotch_context_init_alloc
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
  SCOTCH_Context      contdat;
  long                failnum;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (fiLoaded () == 0) {
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    exit (77);
  }

  for (failnum = 0; ; failnum ++) {
    fiArm (failnum);
    o = SCOTCH_contextInit (&contdat);            /* Error messages are expected */
    if (fiDisarm () == 0) {                       /* No allocation left to fail  */
      if (o != 0) {
        SCOTCH_errorPrint ("main: cannot initialize context");
        exit (EXIT_FAILURE);
      }
      SCOTCH_contextExit (&contdat);
      break;
    }
    if (o == 0) {
      SCOTCH_errorPrint ("main: failure of allocation %ld not reported", failnum);
      exit (EXIT_FAILURE);
    }

    SCOTCH_contextExit (&contdat);                /* Free a context that could not be initialized */
  }
  if (failnum < 1) {                              /* The option array, at least */
    SCOTCH_errorPrint ("main: no allocation was made to fail");
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
