/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks that the affinity mask of the thread that imports
**  a thread pool into a context is the same after the context has
**  been destroyed as before it was created.
**
**  The calling thread first restricts itself to the first core of its
**  mask, so that a mask restored from anything else than what was
**  saved differs from it. It then imports a pool of two threads,
**  itself and one it creates, and destroys the context.
**
**  The test needs the Linux affinity routines and a process allowed
**  to run on two cores at least. Else, it exits with 77.
*/

#define _GNU_SOURCE
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

static SCOTCH_Context       contdat;

static
void *
testImport (
void *                      dataptr)
{
  SCOTCH_contextThreadImport2 (&contdat, 1);      /* Worker thread is captured until the context is destroyed */

  return (NULL);
}

int
main (
int                 argc,
char *              argv[])
{
  cpu_set_t           cpustab[2];                 /* Affinity masks before and after the life of the context */
  pthread_t           thidval;
  int                 corenum;

  SCOTCH_errorProg (argv[0]);

  if (sched_getaffinity (0, sizeof (cpu_set_t), &cpustab[0]) != 0) {
    SCOTCH_errorPrint ("main: cannot get affinity mask");
    exit (77);
  }
  if (CPU_COUNT (&cpustab[0]) < 2) {
    SCOTCH_errorPrint ("main: process must be allowed to run on two cores at least");
    exit (77);
  }
  for (corenum = 0; ! CPU_ISSET (corenum, &cpustab[0]); corenum ++) ;
  CPU_ZERO (&cpustab[0]);                         /* Restrict leader thread to the first of its cores */
  CPU_SET  (corenum, &cpustab[0]);
  if (sched_setaffinity (0, sizeof (cpu_set_t), &cpustab[0]) != 0) {
    SCOTCH_errorPrint ("main: cannot set affinity mask");
    exit (77);
  }

  if (SCOTCH_contextInit (&contdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_contextThreadImport1 (&contdat, 2) != 0) { /* Leader thread calls "Import1" before any others */
    SCOTCH_errorPrint ("main: cannot import thread pool");
    exit (EXIT_FAILURE);
  }
  if (pthread_create (&thidval, NULL, testImport, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot create thread");
    exit (EXIT_FAILURE);
  }
  SCOTCH_contextThreadImport2 (&contdat, 0);      /* Returns once all threads of the pool have been captured */

  SCOTCH_contextExit (&contdat);                  /* Worker thread is released when the context is destroyed */
  pthread_join (thidval, NULL);

  if (sched_getaffinity (0, sizeof (cpu_set_t), &cpustab[1]) != 0) {
    SCOTCH_errorPrint ("main: cannot get affinity mask (2)");
    exit (EXIT_FAILURE);
  }
  if (! CPU_EQUAL (&cpustab[0], &cpustab[1])) {
    SCOTCH_errorPrint ("main: affinity mask of leader thread changed from core %d alone to %d cores, core %d %s",
                       corenum, CPU_COUNT (&cpustab[1]), corenum,
                       CPU_ISSET (corenum, &cpustab[1]) ? "included" : "excluded");
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
