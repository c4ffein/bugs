/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test runs the diffusion bipartitioning method, with a given
**  number of threads, on a band graph: a graph the last two vertices of
**  which are anchors. It checks that the method either reports an error
**  or leaves a bipartition graph that bgraphCheck() finds consistent,
**  and that the threads of the context are still synchronized: a task
**  launched on them is over when all of them have performed it.
**
**  It is meant to be run against a library in which the diffusion
**  values overflow (see bgraph_bipart_df_overflow.sh): the method must
**  then stop, with all of its threads. Threads that wait for one
**  another forever are for the time limit of the test.
**
**  Usage: test_bgraph_bipart_df_overflow graph_file thread_nbr external_gain
**    external_gain : when not zero, one vertex out of four is given this
**                    external gain towards part 0, and one out of four
**                    towards part 1, as in the bipartition graphs of a
**                    mapping onto a target that is not a complete graph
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
  Bgraph              actgrafdat;
  ArchDom             domndat;
  ArchDom             domnsubtab[2];
  Gnum                vflowgttab[2] = { 0, 0 };
  Strat *             straptr;
  volatile int *      flagtab;                    /* Flags set by the threads of the context */
  Gnum                veexval;
  int                 thrdnbr;
  int                 thrdnum;
  FILE *              fileptr;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 4) {
    SCOTCH_errorPrint ("usage: %s graph_file thread_nbr external_gain", argv[0]);
    exit (EXIT_FAILURE);
  }
  thrdnbr = atoi (argv[2]);
  veexval = (Gnum) atoi (argv[3]);
  if (thrdnbr < 1) {
    SCOTCH_errorPrint ("main: invalid parameters");
    exit (EXIT_FAILURE);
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
  if ((SCOTCH_graphInit        (&libgrafdat)                        != 0) ||
      (SCOTCH_contextBindGraph (&contdat, &orggrafdat, &libgrafdat) != 0)) {
    SCOTCH_errorPrint ("main: cannot bind graph to context");
    exit (EXIT_FAILURE);
  }
  if (CONTEXTINIT (libgrafptr)) {
    SCOTCH_errorPrint ("main: cannot get context");
    exit (EXIT_FAILURE);
  }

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

  if ((straptr = stratInit (&bgraphbipartststratab, "d{pass=4}")) == NULL) {
    SCOTCH_errorPrint ("main: invalid strategy");
    exit (EXIT_FAILURE);
  }
  if ((flagtab = malloc (thrdnbr * sizeof (int))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  if (bgraphInit (&actgrafdat, (Graph *) CONTEXTGETOBJECT (libgrafptr), (Arch *) &archdat, domnsubtab, vflowgttab) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize bipartition graph");
    exit (EXIT_FAILURE);
  }
  actgrafdat.contptr    = CONTEXTGETDATA (libgrafptr);
  actgrafdat.s.flagval |= BGRAPHHASANCHORS;       /* The last two vertices of the graph are anchors */

  if (veexval != 0) {                             /* Give external gains to some vertices */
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
        case 0 :                                  /* Vertex is better off in part 0 */
          veextax[vertnum] = veexval;
          break;
        case 2 :                                  /* Vertex is better off in part 1 */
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

  o = bgraphBipartSt (&actgrafdat, straptr);

  if ((o == 0) && (bgraphCheck (&actgrafdat) != 0)) { /* A routine that reports no error leaves a consistent graph */
    SCOTCH_errorPrint ("main: invalid bipartition graph and no error reported");
    exit (EXIT_FAILURE);
  }

  for (thrdnum = 0; thrdnum < thrdnbr; thrdnum ++)
    flagtab[thrdnum] = 0;
  contextThreadLaunch (CONTEXTGETDATA (libgrafptr), (ThreadFunc) testThreadSync, (void *) flagtab);
  for (thrdnum = 0; thrdnum < thrdnbr; thrdnum ++) { /* All threads must have performed the task */
    if (flagtab[thrdnum] != 1) {
      SCOTCH_errorPrint ("main: thread %d is no longer synchronized with the others", thrdnum);
      exit (EXIT_FAILURE);
    }
  }

  bgraphExit (&actgrafdat);
  free ((void *) flagtab);
  stratExit (straptr);
  CONTEXTEXIT (libgrafptr);
  SCOTCH_archExit    (&archdat);
  SCOTCH_graphExit   (&libgrafdat);
  SCOTCH_graphExit   (&orggrafdat);
  SCOTCH_contextExit (&contdat);

  exit (EXIT_SUCCESS);
}
