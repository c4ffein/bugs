/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls kgraphMapRbBgraph(), the routine that builds the
**  bipartition graph of a job of the recursive bipartitioning mapping
**  method, on the subgraph of a graph one vertex of which is fixed,
**  for the first bipartition of a complete graph of four vertices.
**
**  It checks that the routine succeeds when the fixed vertex is on a
**  terminal of the target, and that it returns an error when it is
**  not, or when one of its memory allocations fails. Its callers free
**  the bipartition graph only when it was built: run with
**  LeakSanitizer, the test also checks that a failed call leaves
**  nothing allocated.
**
**  Usage: test_kgraph_map_rb_bgraph graph_file terminal [alloc]
**    terminal : terminal number of the fixed vertex, which is vertex
**               number 5 of the graph
**    alloc    : every allocation of the routine is made to fail in turn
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

#define ARCHSIZ                     4
#define VFIXNUM                     5

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  Context             contdat;
  Graph *             orggrafptr;                 /* Graph with its fixed vertex              */
  Graph               indgrafdat;                 /* Its subgraph, without the fixed vertex   */
  Bgraph              actgrafdat;                 /* The bipartition graph to build           */
  Arch *              archptr;
  ArchDom             domnorg;
  ArchDom             domnsubtab[2];
  Mapping             mappdat;
  KgraphMapRbData     datadat;
  Gnum                vflowgttab[2];
  GraphPart *         orgparttab;
  Anum *              pfixtab;
  Anum                termnum;
  Gnum                vertnum;
  FILE *              fileptr;
  long                failnum;
  int                 failval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc < 3) || (argc > 4) ||
      ((argc == 4) && (strcmp (argv[3], "alloc") != 0))) {
    SCOTCH_errorPrint ("usage: %s graph_file terminal [alloc]", argv[0]);
    exit (EXIT_FAILURE);
  }
  termnum = (Anum) atol (argv[2]);
  failval = (argc == 4);

  if ((failval != 0) && (fiLoaded () == 0)) {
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
  orggrafptr = (Graph *) &grafdat;
  if (orggrafptr->vertnbr <= VFIXNUM) {
    SCOTCH_errorPrint ("main: graph is too small");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archCmplt (&archdat, ARCHSIZ) != 0) {
    SCOTCH_errorPrint ("main: cannot create architecture");
    exit (EXIT_FAILURE);
  }
  archptr = (Arch *) &archdat;
  archDomFrst (archptr, &domnorg);
  if (archDomBipart (archptr, &domnorg, &domnsubtab[0], &domnsubtab[1]) != 0) {
    SCOTCH_errorPrint ("main: cannot bipartition target");
    exit (EXIT_FAILURE);
  }

  if (((orgparttab = malloc (orggrafptr->vertnbr * sizeof (GraphPart))) == NULL) ||
      ((pfixtab    = malloc (orggrafptr->vertnbr * sizeof (Anum)))      == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0; vertnum < orggrafptr->vertnbr; vertnum ++) {
    orgparttab[vertnum] = 0;                      /* Vertex is kept in subgraph */
    pfixtab[vertnum]    = -1;                     /* Vertex is not fixed        */
  }
  orgparttab[VFIXNUM] = 1;
  pfixtab[VFIXNUM]    = termnum;

  if (graphInducePart (orggrafptr, orgparttab - orggrafptr->baseval, orggrafptr->vertnbr - 1, 0, &indgrafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot build induced subgraph");
    exit (EXIT_FAILURE);
  }

  mapInit (&mappdat, orggrafptr, archptr, &domnorg); /* Mapping only has to know its architecture */

  memset (&datadat, 0, sizeof (KgraphMapRbData));
  datadat.grafptr   = orggrafptr;
  datadat.domnorg   = domnorg;
  datadat.mappptr   = &mappdat;
  datadat.r.mappptr = NULL;                       /* No remapping */
  datadat.r.crloval = 1;
  datadat.r.cmloval = 1;
  datadat.pfixtax   = pfixtab - orggrafptr->baseval;
  vflowgttab[0]     =
  vflowgttab[1]     = 0;

  contextInit        (&contdat);
  contextOptionsInit (&contdat);
  if (contextCommit (&contdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }

  for (failnum = 0; ; failnum ++) {
    if (failval != 0)
      fiArm (failnum);
    o = kgraphMapRbBgraph (&datadat, &actgrafdat, &indgrafdat, &mappdat, domnsubtab, vflowgttab, &contdat);
    if (o != 0)                                   /* Nothing to free after a failed call: as its callers */
      memset (&actgrafdat, 0, sizeof (Bgraph));   /* do, forget all of a graph that was not built        */
    if ((failval == 0) || (fiDisarm () == 0))     /* If no allocation was made to fail */
      break;
    if (o == 0) {
      SCOTCH_errorPrint ("main: failure of allocation %ld not reported", failnum);
      exit (EXIT_FAILURE);
    }
  }
  if ((failval != 0) && (failnum < 3)) {          /* The two arrays of the graph and its external gain array */
    SCOTCH_errorPrint ("main: only %ld allocations were made to fail", failnum);
    exit (EXIT_FAILURE);
  }

  if ((termnum >= 0) && (termnum < ARCHSIZ)) {    /* If terminal exists */
    if (o != 0) {
      SCOTCH_errorPrint ("main: cannot build bipartition graph");
      exit (EXIT_FAILURE);
    }
    bgraphExit (&actgrafdat);
  }
  else if (o == 0) {
    SCOTCH_errorPrint ("main: fixed vertex on terminal %ld accepted, target has %ld",
                       (long) termnum, (long) ARCHSIZ);
    exit (EXIT_FAILURE);
  }

  contextExit (&contdat);
  graphExit   (&indgrafdat);
  free        (pfixtab);
  free        (orgparttab);
  SCOTCH_archExit  (&archdat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
