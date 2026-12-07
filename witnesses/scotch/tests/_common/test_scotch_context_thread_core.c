/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test spawns the threads of a context with an explicit table
**  of core numbers, in a process that is allowed to run on two cores
**  only, and checks where every thread may run afterwards:
**  - a thread given a core number c, 0 or 1, is bound to the core of
**    rank c among the two cores of the process;
**  - a thread given the core number -1 is not bound: it keeps the
**    two cores of the process.
**
**  The calling thread first restricts itself to the last two cores of
**  its affinity mask, so that ranks among the cores of the process
**  differ from system core numbers. The threads created by the
**  library are the tasks that appear in /proc/self/task; since they
**  are not known by their rank, the set of their masks is compared
**  with the set of the masks that the table asks for.
**
**  The test needs the Linux affinity routines and a process allowed
**  to run on three cores at least. Else, it exits with 77.
**
**  Usage: test_scotch_context_thread_core corenum...
**    corenum : -1, 0 or 1, for each thread; the first one is for
**              the calling thread
*/

#define _GNU_SOURCE
#include <dirent.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>

#include "scotch.h"

#define TESTTHRDMAX                 16

/* This routine writes the numbers of the
** cores of the given mask into a string.
*/

static
char *
testMaskString (
const cpu_set_t * const     cpusptr,
char * const                bufftab)              /* At least 64 characters */
{
  int                 corenum;
  size_t              buffidx;

  bufftab[0] = '\0';
  for (corenum = 0, buffidx = 0; (corenum < CPU_SETSIZE) && (buffidx < 56); corenum ++) {
    if (CPU_ISSET (corenum, cpusptr))
      buffidx += sprintf (bufftab + buffidx, "%s%d", (buffidx > 0) ? "," : "", corenum);
  }

  return (bufftab);
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Context      contdat;
  cpu_set_t           procdat;                    /* Cores of the process                 */
  cpu_set_t           wanttab[TESTTHRDMAX];       /* Mask wanted for each thread          */
  int                 wantflag[TESTTHRDMAX];      /* Whether a thread was found with it   */
  cpu_set_t           cpusdat;
  int                 coretab[TESTTHRDMAX];
  int                 proctab[2];                 /* Numbers of the cores of the process  */
  int                 thrdnbr;
  int                 thrdnum;
  int                 corenum;
  int                 corenbr;
  pid_t               tidnum;                     /* Task number of the calling thread    */
  int                 tasknbr;
  DIR *               dirptr;
  struct dirent *     entrptr;
  char                bufftab[2][64];

  SCOTCH_errorProg (argv[0]);

  thrdnbr = argc - 1;
  if ((thrdnbr < 2) || (thrdnbr > TESTTHRDMAX)) {
    SCOTCH_errorPrint ("usage: %s corenum...", argv[0]);
    exit (EXIT_FAILURE);
  }
  for (thrdnum = 0; thrdnum < thrdnbr; thrdnum ++) {
    coretab[thrdnum] = atoi (argv[thrdnum + 1]);
    if ((coretab[thrdnum] < -1) || (coretab[thrdnum] > 1)) {
      SCOTCH_errorPrint ("main: core numbers must be -1, 0 or 1");
      exit (EXIT_FAILURE);
    }
  }

  if (sched_getaffinity (0, sizeof (cpu_set_t), &cpusdat) != 0) {
    SCOTCH_errorPrint ("main: cannot get affinity mask");
    exit (77);
  }
  if (CPU_COUNT (&cpusdat) < 3) {
    SCOTCH_errorPrint ("main: process must be allowed to run on three cores at least");
    exit (77);
  }
  for (corenum = CPU_SETSIZE - 1, corenbr = 2; corenbr > 0; corenum --) { /* Keep the last two cores */
    if (CPU_ISSET (corenum, &cpusdat))
      proctab[-- corenbr] = corenum;
  }
  CPU_ZERO (&procdat);
  CPU_SET  (proctab[0], &procdat);
  CPU_SET  (proctab[1], &procdat);
  if (sched_setaffinity (0, sizeof (cpu_set_t), &procdat) != 0) {
    SCOTCH_errorPrint ("main: cannot set affinity mask");
    exit (77);
  }

  for (thrdnum = 0; thrdnum < thrdnbr; thrdnum ++) { /* Compute the mask each thread must have */
    if (coretab[thrdnum] < 0)
      wanttab[thrdnum] = procdat;
    else {
      CPU_ZERO (&wanttab[thrdnum]);
      CPU_SET  (proctab[coretab[thrdnum]], &wanttab[thrdnum]);
    }
    wantflag[thrdnum] = 0;
  }

  if (SCOTCH_contextInit (&contdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_contextThreadSpawn (&contdat, thrdnbr, coretab) != 0) {
    SCOTCH_errorPrint ("main: cannot spawn threads");
    exit (EXIT_FAILURE);
  }

  if (sched_getaffinity (0, sizeof (cpu_set_t), &cpusdat) != 0) { /* Check the calling thread */
    SCOTCH_errorPrint ("main: cannot get affinity mask (2)");
    exit (EXIT_FAILURE);
  }
  if (! CPU_EQUAL (&cpusdat, &wanttab[0])) {
    SCOTCH_errorPrint ("main: calling thread, of core number %d, may run on cores %s instead of %s",
                       coretab[0], testMaskString (&cpusdat, bufftab[0]), testMaskString (&wanttab[0], bufftab[1]));
    exit (EXIT_FAILURE);
  }

  tidnum = (pid_t) syscall (SYS_gettid);          /* Check the threads the library created */
  if ((dirptr = opendir ("/proc/self/task")) == NULL) {
    SCOTCH_errorPrint ("main: cannot list the tasks of the process");
    exit (77);
  }
  for (tasknbr = 0; (entrptr = readdir (dirptr)) != NULL; ) {
    pid_t               tasknum;

    tasknum = (pid_t) atoi (entrptr->d_name);
    if ((tasknum <= 0) || (tasknum == tidnum))    /* Skip "." and "..", and ourselves */
      continue;

    if (sched_getaffinity (tasknum, sizeof (cpu_set_t), &cpusdat) != 0) {
      SCOTCH_errorPrint ("main: cannot get affinity mask (3)");
      exit (EXIT_FAILURE);
    }
    for (thrdnum = 1; thrdnum < thrdnbr; thrdnum ++) {
      if ((wantflag[thrdnum] == 0) && CPU_EQUAL (&cpusdat, &wanttab[thrdnum]))
        break;
    }
    if (thrdnum >= thrdnbr) {
      SCOTCH_errorPrint ("main: a spawned thread may run on cores %s, which no remaining core number of the table gives (the process has cores %s)",
                         testMaskString (&cpusdat, bufftab[0]), testMaskString (&procdat, bufftab[1]));
      exit (EXIT_FAILURE);
    }
    wantflag[thrdnum] = 1;
    tasknbr ++;
  }
  closedir (dirptr);
  if (tasknbr != (thrdnbr - 1)) {
    SCOTCH_errorPrint ("main: %d spawned threads found instead of %d", tasknbr, thrdnbr - 1);
    exit (EXIT_FAILURE);
  }

  SCOTCH_contextExit (&contdat);

  if (sched_getaffinity (0, sizeof (cpu_set_t), &cpusdat) != 0) { /* Calling thread must get its mask back */
    SCOTCH_errorPrint ("main: cannot get affinity mask (4)");
    exit (EXIT_FAILURE);
  }
  if (! CPU_EQUAL (&cpusdat, &procdat)) {
    SCOTCH_errorPrint ("main: calling thread may run on cores %s instead of %s once the context is destroyed",
                       testMaskString (&cpusdat, bufftab[0]), testMaskString (&procdat, bufftab[1]));
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
