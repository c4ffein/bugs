/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds the bipartition graph of a graph, computes an
**  initial bipartition of it with a first strategy, then applies a
**  second bipartitioning strategy to it. It does so again and again,
**  making one more memory allocation of the second strategy fail each
**  time, until none is left to fail. It checks that, when an allocation
**  fails, bgraphBipartSt() either reports an error or leaves a
**  bipartition graph that bgraphCheck() finds consistent, and that the
**  threads of the context are still synchronized: a task launched on
**  them is over when all of them have performed it. The memory
**  errors of a faulty error path are for the sanitizers, or for the
**  system, to catch; threads that wait for one another forever are for
**  the time limit of the test.
**
**  The bipartitioning routines are called directly, so that only their
**  allocations fail, not the ones of the mapping routines above them.
**  The allocations are made to fail by the preloaded shim fishim.c.
**  With FI_FROM in the environment, only the allocations of the
**  routines of that name are concerned.
**
**  Usage: test_bgraph_bipart_alloc graph_file initial_strategy strategy thread_nbr external_gain anchors
**    external_gain : when not zero, one vertex out of four is given this
**                    external gain towards part 0, and one out of four
**                    towards part 1, as in the bipartition graphs of a
**                    mapping onto a target that is not a complete graph
**    anchors       : 1 when the last two vertices of the graph are the
**                    anchors of a band graph, which the diffusion method
**                    requires, 0 when the graph has none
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
#include "../libscotch/bgraph.h"
#include "../libscotch/bgraph_bipart_st.h"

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
  Bgraph              actgrafdat;
  ArchDom             domndat;
  ArchDom             domnsubtab[2];
  Gnum                vflowgttab[2] = { 0, 0 };
  Strat *             inistraptr;
  Strat *             mthstraptr;
  Gnum                veexval;
  int                 vancval;
  volatile int *      flagtab;                    /* Flags set by the threads of the context */
  int                 thrdnbr;
  int                 thrdnum;
  long                failnum;
  FILE *              fileptr;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 7) {
    SCOTCH_errorPrint ("usage: %s graph_file initial_strategy strategy thread_nbr external_gain anchors", argv[0]);
    exit (EXIT_FAILURE);
  }
  thrdnbr = atoi (argv[4]);
  veexval = (Gnum) atoi (argv[5]);
  vancval = atoi (argv[6]);
  if (thrdnbr < 1) {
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

  if ((SCOTCH_archInit  (&archdat)    != 0) ||
      (SCOTCH_archCmplt (&archdat, 2) != 0)) {
    SCOTCH_errorPrint ("main: cannot build architecture");
    exit (EXIT_FAILURE);
  }
  archDomFrst (((Arch *) &archdat), &domndat);
  if (archDomBipart (((Arch *) &archdat), &domndat, &domnsubtab[0], &domnsubtab[1]) != 0) {
    SCOTCH_errorPrint ("main: cannot bipartition domain");
    exit (EXIT_FAILURE);
  }

  if (((inistraptr = stratInit (&bgraphbipartststratab, argv[2])) == NULL) ||
      ((mthstraptr = stratInit (&bgraphbipartststratab, argv[3])) == NULL)) {
    SCOTCH_errorPrint ("main: invalid strategy");
    exit (EXIT_FAILURE);
  }

  if ((flagtab = malloc (thrdnbr * sizeof (int))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  for (failnum = 0; ; failnum ++) {
    int                 failval;

    if (bgraphInit (&actgrafdat, grafptr, (Arch *) &archdat, domnsubtab, vflowgttab) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize bipartition graph");
      exit (EXIT_FAILURE);
    }
    actgrafdat.contptr = CONTEXTGETDATA (libgrafptr);
    if (vancval != 0)
      actgrafdat.s.flagval |= BGRAPHHASANCHORS;

    if (veexval != 0) {                           /* Give external gains to some vertices */
      Gnum *              veextax;
      Gnum                vertnum;
      Gnum                commloadextn0;
      Gnum                commgainextn0;

      if ((veextax = memAlloc (actgrafdat.s.vertnbr * sizeof (Gnum))) == NULL) {
        SCOTCH_errorPrint ("main: out of memory");
        exit (EXIT_FAILURE);
      }
      veextax -= actgrafdat.s.baseval;
      commloadextn0 =
      commgainextn0 = 0;
      for (vertnum = actgrafdat.s.baseval; vertnum < actgrafdat.s.vertnnd; vertnum ++) {
        switch ((vertnum - actgrafdat.s.baseval) % 4) {
          case 0 :                                /* Vertex is better off in part 0 */
            veextax[vertnum] = veexval;
            break;
          case 2 :                                /* Vertex is better off in part 1 */
            veextax[vertnum] = - veexval;
            commloadextn0   += veexval;
            break;
          default :
            veextax[vertnum] = 0;
        }
        commgainextn0 += veextax[vertnum];
      }
      actgrafdat.s.flagval    |= BGRAPHFREEVEEX;
      actgrafdat.veextax       = veextax;
      actgrafdat.commload      = commloadextn0;
      actgrafdat.commgainextn  = commgainextn0;
      actgrafdat.commloadextn0 = commloadextn0;
      actgrafdat.commgainextn0 = commgainextn0;
    }

    SCOTCH_contextRandomReset (&contdat);         /* Same computation at every turn */
    if ((bgraphBipartSt (&actgrafdat, inistraptr) != 0) ||
        (bgraphCheck    (&actgrafdat)             != 0)) {
      SCOTCH_errorPrint ("main: cannot compute initial bipartition");
      exit (EXIT_FAILURE);
    }

    fiArm (failnum);
    o = bgraphBipartSt (&actgrafdat, mthstraptr);
    failval = fiDisarm ();

    if ((failval == 0) && (o != 0)) {             /* No allocation left to fail */
      SCOTCH_errorPrint ("main: cannot bipartition graph");
      exit (EXIT_FAILURE);
    }
    if ((o == 0) && (bgraphCheck (&actgrafdat) != 0)) { /* A routine that reports no error leaves a consistent graph */
      SCOTCH_errorPrint ("main: invalid bipartition graph and no error reported, after failure of allocation %ld",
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

    bgraphExit (&actgrafdat);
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
