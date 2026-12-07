/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks what the Scotch file readers do with a number at
**  and beyond the largest SCOTCH_Num, through SCOTCH_archLoad() of a
**  complete graph architecture "cmplt <number>", the size of which is
**  read by intLoad(): the largest number is loaded as it is, a larger
**  one is rejected and not replaced by its value modulo 2^32 (2^64 when
**  SCOTCH_Num is 64-bit wide).
**
**  Usage: test_arch_load_number_range largest|wraps-low|wraps-high
**    largest    : SCOTCH_NUMMAX
**    wraps-low  : 2^32 + 2 (2^64 + 2), which is 2 once wrapped
**    wraps-high : 5000000000 (25000000000000000000), which once
**                 wrapped is more than its first digits were
*/

#include <stdio.h>
#include <stdint.h>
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
  char                numbtab[32];                /* Number to read, as a string */
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s largest|wraps-low|wraps-high", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (strcmp (argv[1], "largest") == 0)
    sprintf (numbtab, "%lld", (long long) SCOTCH_NUMMAX);
  else if (strcmp (argv[1], "wraps-low") == 0)
    strcpy (numbtab, (sizeof (SCOTCH_Num) > 4) ? "18446744073709551618" : "4294967298");
  else if (strcmp (argv[1], "wraps-high") == 0)
    strcpy (numbtab, (sizeof (SCOTCH_Num) > 4) ? "25000000000000000000" : "5000000000");
  else {
    SCOTCH_errorPrint ("main: invalid argument");
    exit (EXIT_FAILURE);
  }

  if ((fileptr = tmpfile ()) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  fprintf (fileptr, "cmplt %s\n", numbtab);
  rewind  (fileptr);

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  o = SCOTCH_archLoad (&archdat, fileptr);
  fclose (fileptr);

  if (strcmp (argv[1], "largest") == 0) {
    if (o != 0) {
      SCOTCH_errorPrint ("main: cannot load architecture \"cmplt %s\"", numbtab);
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_archSize (&archdat) != SCOTCH_NUMMAX) {
      SCOTCH_errorPrint ("main: architecture \"cmplt %s\" loaded with size %lld",
                         numbtab, (long long) SCOTCH_archSize (&archdat));
      exit (EXIT_FAILURE);
    }
  }
  else if (o == 0) {
    SCOTCH_errorPrint ("main: architecture \"cmplt %s\" loaded, with size %lld",
                       numbtab, (long long) SCOTCH_archSize (&archdat));
    exit (EXIT_FAILURE);
  }

  SCOTCH_archExit (&archdat);

  exit (EXIT_SUCCESS);
}
