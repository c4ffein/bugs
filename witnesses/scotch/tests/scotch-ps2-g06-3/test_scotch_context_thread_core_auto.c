/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test spawns the threads of a context with an automatic number
**  of threads (a negative number: as many threads as the process has
**  cores) and a table of core numbers, and checks that the library
**  does not read the table beyond what its caller could provide.
**
**  The manual documents the table as "an array of thrdnbr integer
**  values". A caller that leaves the number of threads to the library
**  does not know it: the table here holds a single core number, for
**  the calling thread. The table is allocated, so that a memory
**  checker sees any read beyond it.
**
**  The test needs a process allowed to run on two cores at least: on
**  a single core, no thread is spawned. Else, it exits with 77.
*/

#define _GNU_SOURCE
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Context      contdat;
  cpu_set_t           cpusdat;
  int *               coretab;

  SCOTCH_errorProg (argv[0]);

  if ((sched_getaffinity (0, sizeof (cpu_set_t), &cpusdat) != 0) ||
      (CPU_COUNT (&cpusdat) < 2)) {
    SCOTCH_errorPrint ("main: process must be allowed to run on two cores at least");
    exit (77);
  }

  if ((coretab = (int *) malloc (1 * sizeof (int))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  coretab[0] = 0;                                 /* Calling thread on the first core of the process */

  if (SCOTCH_contextInit (&contdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }
  SCOTCH_contextThreadSpawn (&contdat, -1, coretab); /* Either refused or served, without reading beyond the table */

  free (coretab);
  SCOTCH_contextExit (&contdat);

  exit (EXIT_SUCCESS);
}
