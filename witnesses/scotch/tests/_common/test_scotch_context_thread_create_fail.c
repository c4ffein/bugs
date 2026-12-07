/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test makes one of the thread creations of
**  SCOTCH_contextThreadSpawn() fail, and checks that the routine
**  reports the failure and returns, and that the context can then be
**  freed. Run with LeakSanitizer or ThreadSanitizer, it also checks
**  that the aborted start-up leaves nothing allocated and that the
**  threads already launched are released in an orderly way.
**
**  The failure is brought by the pthread_create() of this file, which
**  takes precedence over the one of the system library for the calls
**  of the dynamically linked libScotch. When the library does not go
**  through it (static linking, no thread support), the test cannot
**  run and exits with 77.
**
**  Usage: test_scotch_context_thread_create_fail thrdnbr failnum
**    thrdnbr : number of threads asked for
**    failnum : rank, from 1, of the thread creation that fails; the
**              threads created before it are already running
*/

#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

static int                  creanbr = 0;          /* Number of thread creations asked for  */
static int                  failnum = -1;         /* Rank of the creation that fails, or -1 */

int
pthread_create (
pthread_t *                 thidptr,
const pthread_attr_t *      attrptr,
void *                   (* funcptr) (void *),
void *                      dataptr)
{
  static int             (* realptr) (pthread_t *, const pthread_attr_t *, void * (*) (void *), void *) = NULL;

  if (realptr == NULL)
    realptr = (int (*) (pthread_t *, const pthread_attr_t *, void * (*) (void *), void *)) dlsym (RTLD_NEXT, "pthread_create");

  if (++ creanbr == failnum)
    return (EAGAIN);

  return (realptr (thidptr, attrptr, funcptr, dataptr));
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Context      contdat;
  int                 thrdnbr;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s thrdnbr failnum", argv[0]);
    exit (EXIT_FAILURE);
  }
  thrdnbr = atoi (argv[1]);
  if ((thrdnbr < 2) || (atoi (argv[2]) < 1) || (atoi (argv[2]) >= thrdnbr)) {
    SCOTCH_errorPrint ("main: invalid parameters");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_contextInit (&contdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }

  creanbr = 0;
  failnum = atoi (argv[2]);
  o = SCOTCH_contextThreadSpawn (&contdat, thrdnbr, NULL);
  failnum = -1;

  if (creanbr == 0) {                             /* If library did not use our routine */
    SCOTCH_errorPrint ("main: thread creations of the library cannot be made to fail");
    exit (77);
  }
  if (o == 0) {
    SCOTCH_errorPrint ("main: failure of thread creation not reported");
    exit (EXIT_FAILURE);
  }

  SCOTCH_contextExit (&contdat);                  /* Context must be in a state that allows this */

  if (SCOTCH_contextInit (&contdat) != 0) {       /* Thread system must still be usable */
    SCOTCH_errorPrint ("main: cannot initialize context (2)");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_contextThreadSpawn (&contdat, thrdnbr, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot spawn threads after a failure");
    exit (EXIT_FAILURE);
  }
  SCOTCH_contextExit (&contdat);

  exit (EXIT_SUCCESS);
}
