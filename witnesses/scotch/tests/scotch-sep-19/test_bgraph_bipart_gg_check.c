/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test runs the greedy graph growing bipartitioning method on a
**  bipartition graph the data of which are not consistent: its vertices
**  have external gains, and the sum of these gains that the graph records
**  is not their sum. The method derives the communication gain of its
**  result from that sum, so that the graph it leaves is not consistent
**  either.
**
**  It is meant to be run against a library in which the method was
**  compiled with SCOTCH_DEBUG_BGRAPH2 (see check.sh): the method then
**  checks the graph it leaves with bgraphCheck(), and must return an
**  error when that check fails. The test checks that the method does not
**  report a success for a graph that bgraphCheck() refuses.
**
**  Usage: test_bgraph_bipart_gg_check graph_file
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

#include "scotch.h"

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
  Gnum *              veextax;
  Gnum                vertnum;
  Gnum                commloadextn0;
  Gnum                commgainextn0;
  FILE *              fileptr;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s graph_file", argv[0]);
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

  if ((SCOTCH_contextInit        (&contdat)          != 0) ||
      (SCOTCH_contextThreadSpawn (&contdat, 1, NULL) != 0)) {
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

  if ((straptr = stratInit (&bgraphbipartststratab, "h{pass=1}")) == NULL) {
    SCOTCH_errorPrint ("main: invalid strategy");
    exit (EXIT_FAILURE);
  }

  if (bgraphInit (&actgrafdat, (Graph *) CONTEXTGETOBJECT (libgrafptr), (Arch *) &archdat, domnsubtab, vflowgttab) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize bipartition graph");
    exit (EXIT_FAILURE);
  }
  actgrafdat.contptr = CONTEXTGETDATA (libgrafptr);

  if ((veextax = memAlloc (actgrafdat.s.vertnbr * sizeof (Gnum))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  veextax -= actgrafdat.s.baseval;
  commloadextn0 =
  commgainextn0 = 0;
  for (vertnum = actgrafdat.s.baseval; vertnum < actgrafdat.s.vertnnd; vertnum ++) {
    switch ((vertnum - actgrafdat.s.baseval) % 4) {
      case 0 :                                    /* Vertex is better off in part 0 */
        veextax[vertnum] = 2;
        break;
      case 2 :                                    /* Vertex is better off in part 1 */
        veextax[vertnum] = -2;
        commloadextn0   += 2;
        break;
      default :
        veextax[vertnum] = 0;
    }
    commgainextn0 += veextax[vertnum];
  }
  commgainextn0 ++;                               /* The sum of the external gains that the graph records is wrong */

  actgrafdat.s.flagval    |= BGRAPHFREEVEEX;
  actgrafdat.veextax       = veextax;
  actgrafdat.commload      = commloadextn0;
  actgrafdat.commgainextn  = commgainextn0;
  actgrafdat.commloadextn0 = commloadextn0;
  actgrafdat.commgainextn0 = commgainextn0;

  o = bgraphBipartSt (&actgrafdat, straptr);

  if ((o == 0) && (bgraphCheck (&actgrafdat) != 0)) { /* A routine that checks the graph it leaves does not report a success when the check fails */
    SCOTCH_errorPrint ("main: the method left a bipartition graph that bgraphCheck() refuses, and reported no error");
    exit (EXIT_FAILURE);
  }

  bgraphExit (&actgrafdat);
  stratExit  (straptr);
  CONTEXTEXIT (libgrafptr);
  SCOTCH_archExit    (&archdat);
  SCOTCH_graphExit   (&libgrafdat);
  SCOTCH_graphExit   (&orggrafdat);
  SCOTCH_contextExit (&contdat);

  exit (EXIT_SUCCESS);
}
