/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test gives SCOTCH_archCmpltw() a weight array one weight of
**  which is not strictly positive, and checks that the routine rejects
**  it and leaves the array, which belongs to its caller, as it was. A
**  routine that frees an array that is not its own, or that does not free
**  its own, is for the sanitizers to catch.
**
**  Usage: test_arch_cmpltw_reject weight...
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define WEIGHTMAX                   16

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Arch         archdat;
  SCOTCH_Num          velotab[WEIGHTMAX];
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc < 2) || (argc > (WEIGHTMAX + 1))) {
    SCOTCH_errorPrint ("usage: %s weight...", argv[0]);
    exit (EXIT_FAILURE);
  }
  vertnbr = (SCOTCH_Num) (argc - 1);
  for (vertnum = 0; vertnum < vertnbr; vertnum ++)
    velotab[vertnum] = (SCOTCH_Num) atol (argv[vertnum + 1]);

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  o = SCOTCH_archCmpltw (&archdat, vertnbr, velotab);
  SCOTCH_archExit (&archdat);

  if (o == 0) {
    SCOTCH_errorPrint ("main: invalid weights accepted");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
    if (velotab[vertnum] != (SCOTCH_Num) atol (argv[vertnum + 1])) {
      SCOTCH_errorPrint ("main: weight array modified");
      exit (EXIT_FAILURE);
    }
  }

  exit (EXIT_SUCCESS);
}
