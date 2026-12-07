/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test has several threads work at the same time, each on gain
**  tables of its own, one with logarithmic and one with linear
**  indexing: a thread links its vertices into its table, checks that
**  they come out by ascending gain, and unlinks them.
**
**  Tables that hold different links have nothing to share: no thread
**  may write where another one does. This is for ThreadSanitizer to
**  check; without it, only the order of the links is.
*/

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/gain.h"

#define THRDNBR                     4
#define LINKNBR                     64            /* A power of two */
#define PASSNBR                     8

static
void *
testGain (
void *              dataptr)
{
  GainTabl *          tablptr;
  GainLink            linktab[LINKNBR];
  int                 typenum;
  int                 passnum;
  int                 linknum;

  int * const         erroptr = (int *) dataptr;

  *erroptr = 1;                                   /* Assume an error */

  for (typenum = 0; typenum < 2; typenum ++) {
    if ((tablptr = gainTablInit ((typenum == 0) ? GAINMAX : (GAIN_LINMAX - 1), 4)) == NULL) {
      errorPrint ("testGain: out of memory");
      return (NULL);
    }

    for (passnum = 0; passnum < PASSNBR; passnum ++) {
      for (linknum = 0; linknum < LINKNBR; linknum ++) /* Gains are all the values from -LINKNBR/2 to LINKNBR/2-1, shuffled */
        gainTablAdd (tablptr, &linktab[linknum], (INT) (((linknum * 37) % LINKNBR) - (LINKNBR / 2)));

      for (linknum = 0; linknum < LINKNBR; linknum ++) {
        GainLink *          linkptr;

        linkptr = gainTablFrst (tablptr);
        if ((linkptr < linktab) || (linkptr >= (linktab + LINKNBR)) ||
            ((((linkptr - linktab) * 37) % LINKNBR) != linknum)) {
          errorPrint ("testGain: invalid link of rank %d", linknum);
          return (NULL);
        }
        gainTablDel (tablptr, linkptr);
      }
      if (gainTablFrst (tablptr) != NULL) {
        errorPrint ("testGain: table not empty");
        return (NULL);
      }
    }

    gainTablExit (tablptr);
  }

  *erroptr = 0;
  return (NULL);
}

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
  pthread_t           thrdtab[THRDNBR];
  int                 errotab[THRDNBR];
  int                 thrdnum;

  errorProg (argv[0]);

  if (argc != 1) {
    errorPrint ("usage: %s", argv[0]);
    exit (EXIT_FAILURE);
  }

  for (thrdnum = 0; thrdnum < THRDNBR; thrdnum ++) {
    if (pthread_create (&thrdtab[thrdnum], NULL, testGain, &errotab[thrdnum]) != 0) {
      errorPrint ("main: cannot create thread");
      exit (EXIT_FAILURE);
    }
  }
  for (thrdnum = 0; thrdnum < THRDNBR; thrdnum ++)
    pthread_join (thrdtab[thrdnum], NULL);

  for (thrdnum = 0; thrdnum < THRDNBR; thrdnum ++) {
    if (errotab[thrdnum] != 0) {
      errorPrint ("main: error in thread %d", thrdnum);
      exit (EXIT_FAILURE);
    }
  }

  exit (EXIT_SUCCESS);
}
