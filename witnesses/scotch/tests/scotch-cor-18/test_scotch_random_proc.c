/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test draws the first pseudo-random numbers that each process
**  of a parallel run gets after it has given its process number to
**  SCOTCH_randomProc(), as PT-Scotch programs do, all processes having
**  the same seed. It checks that no two processes get the same
**  numbers. The program runs on one process and takes each process
**  number in turn.
**
**  usage: test_scotch_random_proc seed number_of_processes
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define PROCMAX                     64
#define RANDNBR                     8             /* Number of values drawn per process */
#define RANDMAX                     1000000000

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
  static SCOTCH_Num   randtab[PROCMAX][RANDNBR];
  SCOTCH_Num          seedval;
  int                 procnbr;
  int                 procnum;
  int                 proctmp;
  int                 randnum;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 3) || ((procnbr = atoi (argv[2])) < 2) || (procnbr > PROCMAX)) {
    SCOTCH_errorPrint ("usage: %s seed number_of_processes", argv[0]);
    exit (EXIT_FAILURE);
  }
  seedval = (SCOTCH_Num) atol (argv[1]);

  for (procnum = 0; procnum < procnbr; procnum ++) {
    SCOTCH_randomProc  (procnum);                 /* What process procnum does when it starts */
    SCOTCH_randomSeed  (seedval);
    SCOTCH_randomReset ();
    for (randnum = 0; randnum < RANDNBR; randnum ++)
      randtab[procnum][randnum] = SCOTCH_randomVal (RANDMAX);
  }

  for (procnum = 1; procnum < procnbr; procnum ++) {
    for (proctmp = 0; proctmp < procnum; proctmp ++) {
      if (memcmp (randtab[proctmp], randtab[procnum], RANDNBR * sizeof (SCOTCH_Num)) == 0) {
        SCOTCH_errorPrint ("main: with seed %ld, processes %d and %d get the same pseudo-random numbers (%ld, %ld, %ld...)",
                           (long) seedval, proctmp, procnum,
                           (long) randtab[procnum][0], (long) randtab[procnum][1], (long) randtab[procnum][2]);
        exit (EXIT_FAILURE);
      }
    }
  }

  exit (EXIT_SUCCESS);
}
