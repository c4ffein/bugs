/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  Forced schedule: loaded before the Scotch library, this routine
**  stands for its thread barrier. Every thread leaves the barrier as it
**  does in the library, then some threads sleep for LATE_MS
**  milliseconds, so that they resume after the others have gone on with
**  their work: the thread that started the program, which is thread 0
**  of the tasks it launches, when LATE_WHO is "main"; all the other
**  threads when LATE_WHO is "others".
*/

#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static pthread_t            mainthrd;
static long                 latenbr = 0;          /* Milliseconds the late threads sleep */
static int                  lateval = 0;          /* 1: main thread is late; 0: others   */
static int               (* barrfunc) (void *) = NULL;

__attribute__ ((constructor))
static
void
lateInit (void)
{
  const char *        lateptr;

  mainthrd = pthread_self ();
  if ((lateptr = getenv ("LATE_MS")) != NULL)
    latenbr = atol (lateptr);
  if (((lateptr = getenv ("LATE_WHO")) != NULL) && (strcmp (lateptr, "main") == 0))
    lateval = 1;
  barrfunc = (int (*) (void *)) dlsym (RTLD_NEXT, "_SCOTCHthreadContextBarrier");
}

int
_SCOTCHthreadContextBarrier (
void * const                contptr)
{
  int                 o;

  if (barrfunc == NULL)                           /* Not the library this file was written for */
    abort ();

  o = barrfunc (contptr);
  if ((latenbr > 0) &&
      ((pthread_equal (pthread_self (), mainthrd) != 0) == (lateval != 0))) {
    struct timespec     timedat;

    timedat.tv_sec  = latenbr / 1000;
    timedat.tv_nsec = (latenbr % 1000) * 1000000;
    nanosleep (&timedat, NULL);
  }

  return (o);
}
