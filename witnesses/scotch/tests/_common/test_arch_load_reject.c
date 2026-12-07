/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test loads a target architecture file that is not valid and
**  checks that SCOTCH_archLoad() rejects it, after which the architecture
**  can still be freed.  The memory errors of a faulty error path (double
**  free, free of an uninitialized structure) are for the sanitizers, or
**  for the C library, to catch.
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Arch         archdat;
  FILE *              fileptr;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s invalid_target_file", argv[0]);
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  o = SCOTCH_archLoad (&archdat, fileptr);
  fclose (fileptr);
  SCOTCH_archExit (&archdat);

  if (o == 0) {
    SCOTCH_errorPrint ("main: invalid architecture accepted");
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
