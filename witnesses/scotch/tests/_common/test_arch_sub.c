/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls SCOTCH_archSub() on a complete graph architecture of
**  four vertices, with the terminal list given on the command line, and
**  checks whether the list is accepted. Whatever the outcome, both
**  architectures are freed afterwards, as a caller that initialized them
**  may do.
**
**  Usage: test_arch_sub ok|fail [terminal ...]
**    ok   : the list is valid: the sub-architecture must be built, and
**           its size must be the number of terminals
**    fail : the list is not valid: SCOTCH_archSub() must return an error
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define VNUMMAX                     64

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Arch         orgarchdat;
  SCOTCH_Arch         subarchdat;
  SCOTCH_Num          vnumtab[VNUMMAX];
  SCOTCH_Num          vnumnbr;
  int                 failval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc < 2) || (argc > VNUMMAX + 2) ||
      ((strcmp (argv[1], "ok") != 0) && (strcmp (argv[1], "fail") != 0))) {
    SCOTCH_errorPrint ("usage: %s ok|fail [terminal ...]", argv[0]);
    exit (EXIT_FAILURE);
  }
  failval = (strcmp (argv[1], "fail") == 0);
  for (vnumnbr = 0; vnumnbr + 2 < argc; vnumnbr ++)
    vnumtab[vnumnbr] = (SCOTCH_Num) atol (argv[vnumnbr + 2]);

  if ((SCOTCH_archInit (&orgarchdat) != 0) ||
      (SCOTCH_archInit (&subarchdat) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize architectures");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archCmplt (&orgarchdat, 4) != 0) {
    SCOTCH_errorPrint ("main: cannot create cmplt architecture");
    exit (EXIT_FAILURE);
  }

  o = SCOTCH_archSub (&subarchdat, &orgarchdat, vnumnbr, vnumtab);
  if ((o != 0) && (failval == 0)) {
    SCOTCH_errorPrint ("main: cannot create sub-architecture");
    exit (EXIT_FAILURE);
  }
  if ((o == 0) && (failval != 0)) {
    SCOTCH_errorPrint ("main: invalid terminal list accepted");
    exit (EXIT_FAILURE);
  }
  if ((o == 0) && (SCOTCH_archSize (&subarchdat) != vnumnbr)) {
    SCOTCH_errorPrint ("main: invalid sub-architecture size");
    exit (EXIT_FAILURE);
  }

  SCOTCH_archExit (&subarchdat);
  SCOTCH_archExit (&orgarchdat);

  exit (EXIT_SUCCESS);
}
