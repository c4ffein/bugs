/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls kgraphMapFm(), the k-way Fiduccia-Mattheyses
**  method, on a mapping of a square grid onto the variable-sized
**  complete graph ("varcmplt"). The mapping has two domains, the two
**  halves of the architecture; all the vertices are in the first one.
**  It has no frontier and is not balanced: the method computes another
**  mapping by recursive bipartitioning before refining it. On a
**  variable-sized architecture, recursive bipartitioning goes on until
**  every vertex has a domain of its own: when the grid has more than
**  1024 vertices, the domain array of the mapping has to grow.
**
**  The number of moves that the method may perform is given: with 0,
**  it only computes the frontier and the communication load of the
**  mapping that recursive bipartitioning yielded.
**
**  The method must succeed, and the mapping that it yields must be
**  consistent (kgraphCheck ()).
**
**  Usage: test_kgraph_map_fm_var width movenbr
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../libscotch/module.h"
#include "../libscotch/common.h"
#include "../libscotch/context.h"
#include "../libscotch/gain.h"
#include "../libscotch/fibo.h"
#include "../libscotch/parser.h"
#include "../libscotch/graph.h"
#include "../libscotch/arch.h"
#include "../libscotch/mapping.h"
#include "../libscotch/kgraph.h"
#include "../libscotch/kgraph_map_fm.h"

#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  Context             contdat;
  Kgraph              actgrafdat;
  KgraphMapFmParam    paradat;
  ArchDom             domndat;
  SCOTCH_Num *        verttab;
  SCOTCH_Num *        edgetab;
  SCOTCH_Num          widtnbr;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenbr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s width movenbr", argv[0]);
    exit (EXIT_FAILURE);
  }
  widtnbr = (SCOTCH_Num) atol (argv[1]);
  if (widtnbr < 2) {
    SCOTCH_errorPrint ("main: invalid width");
    exit (EXIT_FAILURE);
  }
  vertnbr = widtnbr * widtnbr;

  if (((verttab = malloc ((vertnbr + 1) * sizeof (SCOTCH_Num))) == NULL) ||
      ((edgetab = malloc (vertnbr * 4   * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0, edgenbr = 0; vertnum < vertnbr; vertnum ++) { /* Build grid */
    SCOTCH_Num          posxval;
    SCOTCH_Num          posyval;

    posxval = vertnum % widtnbr;
    posyval = vertnum / widtnbr;
    verttab[vertnum] = edgenbr;
    if (posxval > 0)
      edgetab[edgenbr ++] = vertnum - 1;
    if (posxval < (widtnbr - 1))
      edgetab[edgenbr ++] = vertnum + 1;
    if (posyval > 0)
      edgetab[edgenbr ++] = vertnum - widtnbr;
    if (posyval < (widtnbr - 1))
      edgetab[edgenbr ++] = vertnum + widtnbr;
  }
  verttab[vertnbr] = edgenbr;

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, 0, vertnbr, verttab, NULL, NULL, NULL, edgenbr, edgetab, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archVcmplt (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot build architecture");
    exit (EXIT_FAILURE);
  }

  contextInit        (&contdat);
  contextOptionsInit (&contdat);
  if (contextCommit (&contdat) != 0) {
    SCOTCH_errorPrint ("main: cannot commit context");
    exit (EXIT_FAILURE);
  }

  if (kgraphInit (&actgrafdat, (Graph *) &grafdat, (Arch *) &archdat, NULL, 0, NULL, 1, 0, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mapping graph");
    exit (EXIT_FAILURE);
  }
  actgrafdat.contptr = &contdat;
  if (mapAlloc (&actgrafdat.m) != 0) {
    SCOTCH_errorPrint ("main: cannot allocate mapping");
    exit (EXIT_FAILURE);
  }

  archDomFrst (actgrafdat.m.archptr, &domndat);   /* Two domains, all vertices in the first one */
  if (archDomBipart (actgrafdat.m.archptr, &domndat, &actgrafdat.m.domntab[0], &actgrafdat.m.domntab[1]) != 0) {
    SCOTCH_errorPrint ("main: cannot bipartition domain");
    exit (EXIT_FAILURE);
  }
  actgrafdat.m.domnnbr = 2;
  memset (actgrafdat.m.parttax + actgrafdat.s.baseval, 0, vertnbr * sizeof (Anum));
  kgraphFron (&actgrafdat);
  kgraphCost (&actgrafdat);
  if ((actgrafdat.fronnbr != 0) ||
      ((actgrafdat.comploaddlt[0] == 0) && (actgrafdat.comploaddlt[1] == 0))) {
    SCOTCH_errorPrint ("main: initial mapping has a frontier or is balanced");
    exit (EXIT_FAILURE);
  }

  paradat.movenbr = (INT) atol (argv[2]);
  paradat.passnbr = ~0;
  paradat.deltval = 0.05;
  if (kgraphMapFm (&actgrafdat, &paradat) != 0) {
    SCOTCH_errorPrint ("main: cannot compute mapping");
    exit (EXIT_FAILURE);
  }

  if ((vertnbr > 1024) && (actgrafdat.m.domnnbr <= 1024)) { /* Else the test does not test what it means to */
    SCOTCH_errorPrint ("main: mapping has %ld domains only, the domain array did not grow", (long) actgrafdat.m.domnnbr);
    exit (EXIT_FAILURE);
  }
  if (kgraphCheck (&actgrafdat) != 0) {
    SCOTCH_errorPrint ("main: inconsistent mapping");
    exit (EXIT_FAILURE);
  }

  kgraphExit (&actgrafdat);
  contextExit (&contdat);
  SCOTCH_archExit  (&archdat);
  SCOTCH_graphExit (&grafdat);
  free (edgetab);
  free (verttab);

  exit (EXIT_SUCCESS);
}
