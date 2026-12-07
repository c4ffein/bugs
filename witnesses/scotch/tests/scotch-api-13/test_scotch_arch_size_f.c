/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test asks the size of a complete-graph architecture through
**  the Fortran interface of SCOTCH_archSize(), "scotchfarchsize", as a
**  Fortran compiler that appends an underscore to external names does.
**  The routine yields the size in an integer of kind SCOTCH_NUMSIZE,
**  that is, a SCOTCH_Num: the test checks that the whole of it is
**  written, whatever it held before.
**
**  usage: test_scotch_arch_size_f
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define ARCHSIZE                    70000

void                        scotchfarchsize_    (SCOTCH_Arch * const, SCOTCH_Num * const);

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
  SCOTCH_Arch         archdat;
  SCOTCH_Num          sizeval;

  SCOTCH_errorProg (argv[0]);

  if ((SCOTCH_archInit  (&archdat)           != 0) ||
      (SCOTCH_archCmplt (&archdat, ARCHSIZE) != 0)) {
    SCOTCH_errorPrint ("main: cannot build architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archSize (&archdat) != ARCHSIZE) {
    SCOTCH_errorPrint ("main: invalid architecture size");
    exit (EXIT_FAILURE);
  }

  sizeval = ~ ((SCOTCH_Num) 0);                   /* All bits set: what an uninitialized variable may hold */
  scotchfarchsize_ (&archdat, &sizeval);
  if (sizeval != ARCHSIZE) {
    SCOTCH_errorPrint ("main: scotchfarchsize yields %lld (0x%llx) for an architecture of %d vertices (SCOTCH_Num is %d bytes)",
                       (long long) sizeval, (unsigned long long) sizeval, ARCHSIZE, (int) sizeof (SCOTCH_Num));
    exit (EXIT_FAILURE);
  }

  SCOTCH_archExit (&archdat);

  exit (EXIT_SUCCESS);
}
