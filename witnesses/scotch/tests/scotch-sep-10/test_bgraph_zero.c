/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a bipartition graph the two parts of which carry
**  fixed vertex loads, puts all of its vertices in part 0 with
**  bgraphZero(), as the "z" bipartitioning method and the coarsest
**  level of the multilevel method do, and checks that the graph is
**  consistent: the load of part 0 counts the vertices of the graph
**  only, as bgraphInit() computes it and as bgraphCheck() requires it.
**
**  Usage: test_bgraph_zero graph_file fixed_load_0 fixed_load_1
*/

#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE               600
#endif /* _XOPEN_SOURCE */
#ifndef __USE_XOPEN2K
#define __USE_XOPEN2K                             /* For POSIX pthread_barrier_t */
#endif /* __USE_XOPEN2K */

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/graph.h"
#include "../libscotch/arch.h"
#include "../libscotch/bgraph.h"

#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  Bgraph              actgrafdat;
  ArchDom             domndat;
  ArchDom             domnsubtab[2];
  Gnum                vflowgttab[2];
  Gnum                compload0;
  Gnum                compload0dlt;
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 4) {
    SCOTCH_errorPrint ("usage: %s graph_file fixed_load_0 fixed_load_1", argv[0]);
    exit (EXIT_FAILURE);
  }
  vflowgttab[0] = (Gnum) atoi (argv[2]);
  vflowgttab[1] = (Gnum) atoi (argv[3]);

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphLoad (&grafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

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

  if (bgraphInit (&actgrafdat, (Graph *) &grafdat, (Arch *) &archdat, domnsubtab, vflowgttab) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize bipartition graph");
    exit (EXIT_FAILURE);
  }
  if (bgraphCheck (&actgrafdat) != 0) {           /* All vertices are in part 0 */
    SCOTCH_errorPrint ("main: invalid initial bipartition graph");
    exit (EXIT_FAILURE);
  }
  compload0    = actgrafdat.compload0;
  compload0dlt = actgrafdat.compload0dlt;

  bgraphZero (&actgrafdat);                       /* All vertices are in part 0 again */

  if ((actgrafdat.compload0    != compload0) ||
      (actgrafdat.compload0dlt != compload0dlt)) {
    SCOTCH_errorPrint ("main: load of part 0 is " GNUMSTRING " after bgraphZero, was " GNUMSTRING " with the same vertices in it; fixed loads are " GNUMSTRING " and " GNUMSTRING,
                       actgrafdat.compload0, compload0, vflowgttab[0], vflowgttab[1]);
    exit (EXIT_FAILURE);
  }
  if (bgraphCheck (&actgrafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid bipartition graph after bgraphZero");
    exit (EXIT_FAILURE);
  }

  bgraphExit       (&actgrafdat);
  SCOTCH_archExit  (&archdat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
