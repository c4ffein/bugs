/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test creates a hypercube architecture of the given dimension,
**  from a file or with SCOTCH_archHcub(), and checks that it has
**  2^dimension terminals, the last of which is a domain of size 1. A
**  dimension that the library rejects must be one for which 2^dimension
**  does not fit in a SCOTCH_Num.
**
**  Usage: test_arch_hcub_size load|build dimension
*/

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
  SCOTCH_ArchDom      domndat;
  SCOTCH_Num          dimnnbr;
  SCOTCH_Num          dimnmax;                    /* Largest dimension the terminals of which a SCOTCH_Num can number */
  SCOTCH_Num          termnbr;
  FILE *              fileptr;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 3) ||
      ((strcmp (argv[1], "load") != 0) && (strcmp (argv[1], "build") != 0))) {
    SCOTCH_errorPrint ("usage: %s load|build dimension", argv[0]);
    exit (EXIT_FAILURE);
  }
  dimnnbr = (SCOTCH_Num) atol (argv[2]);
  dimnmax = (SCOTCH_Num) (sizeof (SCOTCH_Num) << 3) - 2;

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }

  if (strcmp (argv[1], "load") == 0) {
    if ((fileptr = tmpfile ()) == NULL) {
      SCOTCH_errorPrint ("main: cannot open temporary file");
      exit (EXIT_FAILURE);
    }
    fprintf (fileptr, "hcub %lld\n", (long long) dimnnbr);
    rewind  (fileptr);

    o = SCOTCH_archLoad (&archdat, fileptr);
    fclose (fileptr);
  }
  else
    o = SCOTCH_archHcub (&archdat, dimnnbr);

  if (o != 0) {                                   /* If dimension rejected */
    if ((dimnnbr >= 1) && (dimnnbr <= dimnmax)) {
      SCOTCH_errorPrint ("main: valid dimension rejected");
      exit (EXIT_FAILURE);
    }
    exit (EXIT_SUCCESS);
  }
  if ((dimnnbr < 1) || (dimnnbr > dimnmax)) {
    SCOTCH_errorPrint ("main: invalid dimension accepted");
    exit (EXIT_FAILURE);
  }

  termnbr = (SCOTCH_Num) 1 << dimnnbr;
  if (SCOTCH_archSize (&archdat) != termnbr) {
    SCOTCH_errorPrint ("main: invalid architecture size (%lld, should be %lld)",
                       (long long) SCOTCH_archSize (&archdat), (long long) termnbr);
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archDomTerm (&archdat, &domndat, termnbr - 1) != 0) {
    SCOTCH_errorPrint ("main: cannot get domain of last terminal");
    exit (EXIT_FAILURE);
  }
  if ((SCOTCH_archDomNum  (&archdat, &domndat) != (termnbr - 1)) ||
      (SCOTCH_archDomSize (&archdat, &domndat) != 1)) {
    SCOTCH_errorPrint ("main: invalid domain of last terminal");
    exit (EXIT_FAILURE);
  }

  SCOTCH_archExit (&archdat);

  exit (EXIT_SUCCESS);
}
