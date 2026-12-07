/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks that the 64-bit interface of the pseudo-random
**  generator is 64-bit wide whatever the size of INT.
**
**  Usage: test_common_random_wide value|spawn
**    value : every bit of the UINT64 values returned by intRandVal2 ()
**            is set in some of them
**    spawn : two generators spawned by intRandSpawn () from states
**            that differ by one bit of their upper half are not the
**            same generator
*/

#include <string.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"

#include "scotch.h"

#define RANDNBR                     1000
#define SEEDVAL                     1

int
main (
int                 argc,
char *              argv[])
{
  IntRandContext      randdat;
  int                 randnum;

  errorProg (argv[0]);

  if (argc != 2) {
    errorPrint ("usage: %s value|spawn", argv[0]);
    exit       (EXIT_FAILURE);
  }

  memset (&randdat, 0, sizeof (IntRandContext));
  intRandProc (&randdat, 0);
  intRandSeed (&randdat, SEEDVAL);

  if (strcmp (argv[1], "value") == 0) {
    UINT64              bitsval;                  /* Bits set in at least one value */

    for (randnum = 0, bitsval = 0; randnum < RANDNBR; randnum ++)
      bitsval |= intRandVal2 (&randdat);

    if (bitsval != ~ ((UINT64) 0)) {
      errorPrint ("main: bits 0x%016llx are set in none of %d values of intRandVal2 ()",
                  (unsigned long long) ~bitsval, RANDNBR);
      exit       (EXIT_FAILURE);
    }
  }
  else if (strcmp (argv[1], "spawn") == 0) {
    IntRandContext      rnewtab[2];
    int                 samenbr;                  /* Number of identical values */

    memset (rnewtab, 0, 2 * sizeof (IntRandContext));

    intRandSpawn (&randdat, 0, &rnewtab[0]);
    randdat.statdat.randtab[0] ^= ((UINT64) 1) << 40; /* Another state, with the same lower half */
    intRandSpawn (&randdat, 0, &rnewtab[1]);

    for (randnum = 0, samenbr = 0; randnum < RANDNBR; randnum ++) {
      if (intRandVal2 (&rnewtab[0]) == intRandVal2 (&rnewtab[1]))
        samenbr ++;
    }

    if (samenbr == RANDNBR) {
      errorPrint ("main: generators spawned from states that differ by bit 40 yield the same %d values", RANDNBR);
      exit       (EXIT_FAILURE);
    }
  }
  else {
    errorPrint ("main: invalid argument");
    exit       (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
