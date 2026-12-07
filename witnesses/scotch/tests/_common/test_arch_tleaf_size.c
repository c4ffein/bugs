/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test gives a tree-leaf architecture of two levels, the number of
**  terminals of which does not fit in a SCOTCH_Num, to SCOTCH_archLoad()
**  or to SCOTCH_archTleaf(), and checks that it is rejected. The two
**  level sizes are computed from the size of SCOTCH_Num.
**
**  Usage: test_arch_tleaf_size load|build zero|above
**    load  : the architecture is read from a file by SCOTCH_archLoad()
**    build : it is built by SCOTCH_archTleaf()
**    zero  : the product of the two sizes, 2^(n/2) * 2^(n/2) for a
**            SCOTCH_Num of n bits, is 0 once truncated to n bits
**    above : the truncated product, of 2^(n/2+1) * (2^(n/2-1) + 1), is
**            the first of the two sizes: it is not smaller than it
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
  SCOTCH_Num          sizetab[2];
  SCOTCH_Num          linktab[2];
  FILE *              fileptr;
  int                 halfnbr;                    /* Half of the number of bits of a SCOTCH_Num */
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 3) ||
      ((strcmp (argv[1], "load") != 0) && (strcmp (argv[1], "build") != 0)) ||
      ((strcmp (argv[2], "zero") != 0) && (strcmp (argv[2], "above") != 0))) {
    SCOTCH_errorPrint ("usage: %s load|build zero|above", argv[0]);
    exit (EXIT_FAILURE);
  }

  halfnbr = (int) (sizeof (SCOTCH_Num) << 2);
  if (strcmp (argv[2], "zero") == 0) {
    sizetab[0] =
    sizetab[1] = (SCOTCH_Num) 1 << halfnbr;
  }
  else {
    sizetab[0] =  (SCOTCH_Num) 1 << (halfnbr + 1);
    sizetab[1] = ((SCOTCH_Num) 1 << (halfnbr - 1)) + 1;
  }
  linktab[0] =
  linktab[1] = 1;

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }

  if (strcmp (argv[1], "load") == 0) {
    if ((fileptr = tmpfile ()) == NULL) {
      SCOTCH_errorPrint ("main: cannot open temporary file");
      exit (EXIT_FAILURE);
    }
    fprintf (fileptr, "tleaf 2 %lld 1 %lld 1\n", (long long) sizetab[0], (long long) sizetab[1]);
    rewind  (fileptr);

    o = SCOTCH_archLoad (&archdat, fileptr);
    fclose (fileptr);
  }
  else
    o = SCOTCH_archTleaf (&archdat, 2, sizetab, linktab);

  if (o == 0) {
    SCOTCH_errorPrint ("main: architecture of %lld times %lld terminals accepted, with size %lld",
                       (long long) sizetab[0], (long long) sizetab[1], (long long) SCOTCH_archSize (&archdat));
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
