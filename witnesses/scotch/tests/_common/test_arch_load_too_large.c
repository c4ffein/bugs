/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test writes the description of a target architecture the size
**  or the overall weight of which does not fit in a SCOTCH_Num, and
**  checks that SCOTCH_archLoad() rejects it, after which the
**  architecture can still be freed.
**
**  Usage: test_arch_load_too_large word...
**
**  The words are those of the target file. So that the same description
**  does not fit whatever the size of SCOTCH_Num, a word that starts with
**  '@' is a number computed from that size (N bits):
**    @<k>  : k times 2^(N/2-2). @4 times @4 is 2^N, which wraps to 0;
**            @5 times @4 wraps to 2^(N-2), greater than @5 and @4
**    @half : SCOTCH_NUMMAX / 2 + 1. Two of them add up to more than
**            SCOTCH_NUMMAX
**    @max  : SCOTCH_NUMMAX
*/

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Arch         archdat;
  FILE *              fileptr;
  SCOTCH_Num          unitval;
  int                 argnum;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc < 2) {
    SCOTCH_errorPrint ("usage: %s word...", argv[0]);
    exit (EXIT_FAILURE);
  }

  if ((fileptr = tmpfile ()) == NULL) {
    SCOTCH_errorPrint ("main: cannot open temporary file");
    exit (EXIT_FAILURE);
  }

  unitval = ((SCOTCH_Num) 1) << ((sizeof (SCOTCH_Num) * 4) - 2);
  for (argnum = 1; argnum < argc; argnum ++) {
    if (argv[argnum][0] != '@')
      fprintf (fileptr, "%s ", argv[argnum]);
    else if (strcmp (argv[argnum], "@max") == 0)
      fprintf (fileptr, "%lld ", (long long) SCOTCH_NUMMAX);
    else if (strcmp (argv[argnum], "@half") == 0)
      fprintf (fileptr, "%lld ", (long long) (SCOTCH_NUMMAX / 2) + 1);
    else
      fprintf (fileptr, "%lld ", (long long) unitval * atoll (argv[argnum] + 1));
  }
  fprintf (fileptr, "\n");
  rewind  (fileptr);

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  o = SCOTCH_archLoad (&archdat, fileptr);
  fclose (fileptr);

  if (o == 0) {
    SCOTCH_errorPrint ("main: architecture that does not fit accepted (%s of size %lld)", argv[1], (long long) SCOTCH_archSize (&archdat));
    exit (EXIT_FAILURE);
  }
  SCOTCH_archExit (&archdat);

  exit (EXIT_SUCCESS);
}
