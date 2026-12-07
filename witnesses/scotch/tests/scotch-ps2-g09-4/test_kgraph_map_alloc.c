/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds the k-way mapping graph of a graph onto a complete
**  graph, computes an initial mapping of it with a first strategy, then
**  applies a second mapping strategy to it. It does so again and again,
**  making one more memory allocation of the second strategy fail each
**  time, until none is left to fail. It checks that, when an allocation
**  fails, kgraphMapSt() either reports an error or leaves a mapping
**  graph that kgraphCheck() finds consistent, and that the threads of
**  the context are still synchronized: a task launched on them is over
**  when all of them have performed it. The memory errors of a
**  faulty error path are for the sanitizers, or for the system, to
**  catch; threads that wait for one another forever are for the time
**  limit of the test.
**
**  The mapping routines are called directly, so that the allocations of
**  the second strategy only are made to fail, by the preloaded shim
**  fishim.c.
**
**  Usage: test_kgraph_map_alloc graph_file part_nbr initial_strategy strategy thread_nbr
*/

#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE               600
#endif /* _XOPEN_SOURCE */
#ifndef __USE_XOPEN2K
#define __USE_XOPEN2K                             /* For POSIX pthread_barrier_t */
#endif /* __USE_XOPEN2K */

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/context.h"
#include "../libscotch/parser.h"
#include "../libscotch/graph.h"
#include "../libscotch/arch.h"
#include "../libscotch/mapping.h"
#include "../libscotch/kgraph.h"
#include "../libscotch/kgraph_map_st.h"

#include <time.h>

#include "scotch.h"
#include "../_common/fishim.h"

/* This routine is run by all the threads of the
** context at the same time: each of them says it
** ran it, the main thread at once, the others
** after a while. The task is over when all of them
** have returned, and not before.
*/

static
void
testThreadSync (
ThreadDescriptor * restrict const descptr,
volatile int * const              flagtab)
{
  if (threadNum (descptr) != 0) {
    struct timespec     timedat = { 0, 20000000 }; /* 20 ms */

    nanosleep (&timedat, NULL);
  }
  flagtab[threadNum (descptr)] = 1;
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Context      contdat;
  SCOTCH_Graph        orggrafdat;                 /* Graph as loaded          */
  SCOTCH_Graph        libgrafdat;                 /* Graph bound to a context */
  SCOTCH_Graph *      libgrafptr = &libgrafdat;
  SCOTCH_Arch         archdat;
  CONTEXTDECL        (libgrafptr);
  Graph *             grafptr;
  Kgraph              mapgrafdat;
  ArchDom             domnorg;
  Strat *             inistraptr;
  Strat *             mthstraptr;
  SCOTCH_Num          partnbr;
  volatile int *      flagtab;                    /* Flags set by the threads of the context */
  int                 thrdnbr;
  int                 thrdnum;
  long                failnum;
  FILE *              fileptr;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 6) {
    SCOTCH_errorPrint ("usage: %s graph_file part_nbr initial_strategy strategy thread_nbr", argv[0]);
    exit (EXIT_FAILURE);
  }
  partnbr = (SCOTCH_Num) atol (argv[2]);
  thrdnbr = atoi (argv[5]);
  if ((partnbr < 1) || (thrdnbr < 1)) {
    SCOTCH_errorPrint ("main: invalid parameters");
    exit (EXIT_FAILURE);
  }

  if (fiLoaded () == 0) {
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    exit (77);
  }

  if (SCOTCH_graphInit (&orggrafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphLoad (&orggrafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  if ((SCOTCH_contextInit        (&contdat)                != 0) ||
      (SCOTCH_contextThreadSpawn (&contdat, thrdnbr, NULL) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }
  SCOTCH_contextRandomSeed (&contdat, 1);
  if ((SCOTCH_graphInit        (&libgrafdat)                        != 0) ||
      (SCOTCH_contextBindGraph (&contdat, &orggrafdat, &libgrafdat) != 0)) {
    SCOTCH_errorPrint ("main: cannot bind graph to context");
    exit (EXIT_FAILURE);
  }
  if (CONTEXTINIT (libgrafptr)) {
    SCOTCH_errorPrint ("main: cannot get context");
    exit (EXIT_FAILURE);
  }
  grafptr = (Graph *) CONTEXTGETOBJECT (libgrafptr);

  if ((SCOTCH_archInit  (&archdat)          != 0) ||
      (SCOTCH_archCmplt (&archdat, partnbr) != 0)) {
    SCOTCH_errorPrint ("main: cannot build architecture");
    exit (EXIT_FAILURE);
  }
  archDomFrst (((Arch *) &archdat), &domnorg);

  if (((inistraptr = stratInit (&kgraphmapststratab, argv[3])) == NULL) ||
      ((mthstraptr = stratInit (&kgraphmapststratab, argv[4])) == NULL)) {
    SCOTCH_errorPrint ("main: invalid strategy");
    exit (EXIT_FAILURE);
  }

  if ((flagtab = malloc (thrdnbr * sizeof (int))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  for (failnum = 0; ; failnum ++) {
    int                 failval;

    if (kgraphInit (&mapgrafdat, grafptr, (Arch *) &archdat, &domnorg, 0, NULL, 1, 1, NULL) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize mapping graph");
      exit (EXIT_FAILURE);
    }
    mapgrafdat.contptr = CONTEXTGETDATA (libgrafptr);

    SCOTCH_contextRandomReset (&contdat);         /* Same computation at every turn */
    if ((kgraphMapSt (&mapgrafdat, inistraptr) != 0) ||
        (kgraphCheck (&mapgrafdat)             != 0)) {
      SCOTCH_errorPrint ("main: cannot compute initial mapping");
      exit (EXIT_FAILURE);
    }

    fiArm (failnum);
    o = kgraphMapSt (&mapgrafdat, mthstraptr);
    failval = fiDisarm ();

    if ((failval == 0) && (o != 0)) {             /* No allocation left to fail */
      SCOTCH_errorPrint ("main: cannot map graph");
      exit (EXIT_FAILURE);
    }
    if ((o == 0) && (kgraphCheck (&mapgrafdat) != 0)) { /* A routine that reports no error leaves a consistent graph */
      SCOTCH_errorPrint ("main: invalid mapping graph and no error reported, after failure of allocation %ld",
                         (failval != 0) ? failnum : -1L);
      exit (EXIT_FAILURE);
    }

    for (thrdnum = 0; thrdnum < thrdnbr; thrdnum ++)
      flagtab[thrdnum] = 0;
    contextThreadLaunch (CONTEXTGETDATA (libgrafptr), (ThreadFunc) testThreadSync, (void *) flagtab);
    for (thrdnum = 0; thrdnum < thrdnbr; thrdnum ++) { /* All threads must have performed the task */
      if (flagtab[thrdnum] != 1) {
        SCOTCH_errorPrint ("main: thread %d is no longer synchronized with the others, after failure of allocation %ld",
                           thrdnum, (failval != 0) ? failnum : -1L);
        exit (EXIT_FAILURE);
      }
    }

    kgraphExit (&mapgrafdat);
    if (failval == 0)
      break;
  }
  if (failnum < 1) {
    SCOTCH_errorPrint ("main: no allocation was made to fail");
    exit (EXIT_FAILURE);
  }

  free ((void *) flagtab);
  stratExit (mthstraptr);
  stratExit (inistraptr);
  CONTEXTEXIT (libgrafptr);
  SCOTCH_archExit    (&archdat);
  SCOTCH_graphExit   (&libgrafdat);
  SCOTCH_graphExit   (&orggrafdat);
  SCOTCH_contextExit (&contdat);

  exit (EXIT_SUCCESS);
}
