/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls kgraphMapRb(), the recursive bipartitioning
**  mapping method, on a graph and a target architecture, making every
**  memory allocation of the routine fail in turn. It checks that the
**  routine returns an error each time, and succeeds when no allocation
**  fails.
**
**  The bipartitioning strategy is the default one of the method, which
**  is empty: the allocations are those of the recursion itself.
**
**  Usage: test_kgraph_map_rb_alloc graph_file cmplt|hcub size
**    cmplt size : target is a complete graph of size vertices
**    hcub size  : target is a hypercube of dimension size
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/context.h"
#include "../libscotch/parser.h"
#include "../libscotch/graph.h"
#include "../libscotch/arch.h"
#include "../libscotch/mapping.h"
#include "../libscotch/bgraph.h"
#include "../libscotch/kgraph.h"
#include "../libscotch/kgraph_map_rb.h"

#include "scotch.h"
#include "../_common/fishim.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  Context             contdat;
  Kgraph              mapgrafdat;
  KgraphMapRbParam    paradat;
  Arch *              archptr;
  ArchDom             domnorg;
  FILE *              fileptr;
  long                failnum;
  int                 failval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 4) ||
      ((strcmp (argv[2], "cmplt") != 0) && (strcmp (argv[2], "hcub") != 0))) {
    SCOTCH_errorPrint ("usage: %s graph_file cmplt|hcub size", argv[0]);
    exit (EXIT_FAILURE);
  }

  if (fiLoaded () == 0) {
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    exit (77);
  }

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

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  o = (strcmp (argv[2], "hcub") == 0) ? SCOTCH_archHcub  (&archdat, (SCOTCH_Num) atol (argv[3]))
                                      : SCOTCH_archCmplt (&archdat, (SCOTCH_Num) atol (argv[3]));
  if (o != 0) {
    SCOTCH_errorPrint ("main: cannot create architecture");
    exit (EXIT_FAILURE);
  }
  archptr = (Arch *) &archdat;
  archDomFrst (archptr, &domnorg);

  contextInit        (&contdat);
  contextOptionsInit (&contdat);
  if (contextCommit (&contdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }

  paradat.flagjobtie = 1;                         /* Default parameters of the method */
  paradat.flagmaptie = 1;
  paradat.polival    = KGRAPHMAPRBPOLINGSIZE;
  paradat.strat      = &stratdummy;
  paradat.kbalval    = 0.05;

  for (failnum = 0; ; failnum ++) {
    if (kgraphInit (&mapgrafdat, (Graph *) &grafdat, archptr, &domnorg, 0, NULL, 1, 1, NULL) != 0) {
      SCOTCH_errorPrint ("main: cannot initialize mapping graph");
      exit (EXIT_FAILURE);
    }
    mapgrafdat.contptr = &contdat;

    fiArm (failnum);
    o = kgraphMapRb (&mapgrafdat, &paradat);
    failval = fiDisarm ();
    kgraphExit (&mapgrafdat);

    if (failval == 0) {                           /* No allocation left to fail */
      if (o != 0) {
        SCOTCH_errorPrint ("main: cannot compute mapping");
        exit (EXIT_FAILURE);
      }
      break;
    }
    if (o == 0) {
      SCOTCH_errorPrint ("main: failure of allocation %ld not reported", failnum);
      exit (EXIT_FAILURE);
    }
  }
  if (failnum < 3) {                              /* The mapping arrays and one bipartition graph, at least */
    SCOTCH_errorPrint ("main: only %ld allocations were made to fail", failnum);
    exit (EXIT_FAILURE);
  }

  contextExit (&contdat);
  SCOTCH_archExit  (&archdat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
