/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test makes every memory allocation of the lexical analyzer of
**  the strategy parser fail in turn while SCOTCH_stratGraphOrder()
**  parses a strategy string, and checks that the routine returns, with
**  an error, each time: a library routine that lacks memory hands the
**  matter over to its caller, it does not end the process.
**
**  The allocations are made to fail by the preloaded fishim.so, which
**  FI_FROM restricts to the ones of the lexical analyzer.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "scotch.h"
#include "../_common/fishim.h"

static long                 failnum = 0;          /* Index of the allocation that fails          */
static int                  callflag = 0;         /* Set while the routine under test is running */

/* This routine is called when the process exits.
** If it does so from within the routine under
** test, the test fails.
*/

static
void
exitCheck (void)
{
  if (callflag != 0) {
    fiDisarm ();
    SCOTCH_errorPrint ("main: SCOTCH_stratGraphOrder called exit() when allocation %ld of the strategy lexer failed", failnum);
    fflush (NULL);
    _exit  (EXIT_FAILURE);
  }
}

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
  SCOTCH_Strat        stradat;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (fiLoaded () == 0) {
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    exit (77);
  }
  if (atexit (exitCheck) != 0) {
    SCOTCH_errorPrint ("main: cannot register exit routine");
    exit (EXIT_FAILURE);
  }

  for ( ; ; failnum ++) {
    if (SCOTCH_stratInit (&stradat) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize strategy");
      exit (EXIT_FAILURE);
    }

    fiArm (failnum);
    callflag = 1;
    o = SCOTCH_stratGraphOrder (&stradat, "n{sep=m{vert=100,low=h{pass=10},asc=f{bal=0.2}},ole=s,ose=g}");
    callflag = 0;
    if (fiDisarm () == 0) {                       /* No allocation left to fail */
      if (o != 0) {
        SCOTCH_errorPrint ("main: cannot parse strategy");
        exit (EXIT_FAILURE);
      }
      SCOTCH_stratExit (&stradat);
      break;
    }
    if (o == 0) {
      SCOTCH_errorPrint ("main: failure of allocation %ld not reported", failnum);
      exit (EXIT_FAILURE);
    }
    SCOTCH_stratExit (&stradat);
  }
  if (failnum < 2) {                              /* The state of the lexer and its buffer, at least */
    SCOTCH_errorPrint ("main: only %ld allocations were made to fail", failnum);
    exit (77);
  }

  exit (EXIT_SUCCESS);
}
