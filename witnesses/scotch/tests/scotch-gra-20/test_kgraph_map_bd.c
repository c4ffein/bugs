/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls kgraphMapBd(), the k-way band method, on a mapping
**  of a 24x24 grid onto the complete graph with 8 vertices. The
**  mapping has two domains, the two halves of the architecture, and a
**  jagged frontier in the middle of the grid.
**
**  Usage: test_kgraph_map_bd parts|alloc
**    parts : the strategy applied to the band graph is recursive
**            bipartitioning, which maps the band graph anew and yields
**            8 domains instead of 2. The vertices that are not in the
**            band keep their part numbers, 0 and 1, which would then
**            refer to other domains: the method does not support
**            this, and must reject it ("change in band graph number
**            of parts not supported"). It must leave nothing
**            allocated, which is for a leak checker to tell.
**    alloc : the strategy applied to the band graph is the empty one.
**            Every memory allocation of the method is made to fail in
**            turn; each failure must be reported. Run with a leak
**            checker, this also checks that a failed kgraphMapBd()
**            leaves nothing allocated.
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
#include "../libscotch/kgraph.h"
#include "../libscotch/kgraph_map_bd.h"
#include "../libscotch/kgraph_map_st.h"

#include "scotch.h"
#include "../_common/fishim.h"

#define WIDTNBR                     24
#define VERTNBR                     (WIDTNBR * WIDTNBR)

static
void
testMapSet (
Kgraph * restrict const         grafptr,
const ArchDom * restrict const  domntab)
{
  Gnum                vertnum;

  grafptr->m.domnnbr    = 2;
  grafptr->m.domntab[0] = domntab[0];
  grafptr->m.domntab[1] = domntab[1];
  for (vertnum = 0; vertnum < VERTNBR; vertnum ++) {
    Gnum                posxval;
    Gnum                posyval;

    posxval = vertnum % WIDTNBR;
    posyval = vertnum / WIDTNBR;
    grafptr->m.parttax[grafptr->s.baseval + vertnum] = ((posxval + (posyval % 3)) < (WIDTNBR / 2)) ? 0 : 1;
  }
  kgraphFron (grafptr);
  kgraphCost (grafptr);
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  Context             contdat;
  Kgraph              actgrafdat;
  KgraphMapBdParam    paradat;
  ArchDom             domndat;
  ArchDom             domntab[2];
  SCOTCH_Num *        verttab;
  SCOTCH_Num *        edgetab;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenbr;
  Anum                domnnbr;
  long                failnum;
  int                 allcval;
  int                 chekval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 2) || ((strcmp (argv[1], "parts") != 0) && (strcmp (argv[1], "alloc") != 0))) {
    SCOTCH_errorPrint ("usage: %s parts|alloc", argv[0]);
    exit (EXIT_FAILURE);
  }
  allcval = (strcmp (argv[1], "alloc") == 0);
  if ((allcval != 0) && (fiLoaded () == 0)) {
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    exit (77);
  }

  if (((verttab = malloc ((VERTNBR + 1) * sizeof (SCOTCH_Num))) == NULL) ||
      ((edgetab = malloc (VERTNBR * 4   * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  for (vertnum = 0, edgenbr = 0; vertnum < VERTNBR; vertnum ++) { /* Build grid */
    SCOTCH_Num          posxval;
    SCOTCH_Num          posyval;

    posxval = vertnum % WIDTNBR;
    posyval = vertnum / WIDTNBR;
    verttab[vertnum] = edgenbr;
    if (posxval > 0)
      edgetab[edgenbr ++] = vertnum - 1;
    if (posxval < (WIDTNBR - 1))
      edgetab[edgenbr ++] = vertnum + 1;
    if (posyval > 0)
      edgetab[edgenbr ++] = vertnum - WIDTNBR;
    if (posyval < (WIDTNBR - 1))
      edgetab[edgenbr ++] = vertnum + WIDTNBR;
  }
  verttab[VERTNBR] = edgenbr;

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, 0, VERTNBR, verttab, NULL, NULL, NULL, edgenbr, edgetab, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archCmplt (&archdat, 8) != 0) {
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
  archDomFrst (actgrafdat.m.archptr, &domndat);
  if (archDomBipart (actgrafdat.m.archptr, &domndat, &domntab[0], &domntab[1]) != 0) {
    SCOTCH_errorPrint ("main: cannot bipartition domain");
    exit (EXIT_FAILURE);
  }

  paradat.distmax  = 4;
  paradat.stratbnd = stratInit (&kgraphmapststratab, (allcval != 0) ? "" : "r{sep=h{pass=10}}");
  paradat.stratorg = stratInit (&kgraphmapststratab, "");
  if ((paradat.stratbnd == NULL) || (paradat.stratorg == NULL)) {
    SCOTCH_errorPrint ("main: cannot build strategies");
    exit (EXIT_FAILURE);
  }

  chekval = 0;                                    /* Assume everything will go well */
  domnnbr = 2;
  failnum = 0;
  if (allcval == 0) {
    testMapSet (&actgrafdat, domntab);
    o = kgraphMapBd (&actgrafdat, &paradat);
    domnnbr = actgrafdat.m.domnnbr;
    if ((o == 0) && (domnnbr != 2))               /* If the mapping of the band graph was accepted */
      chekval = 1;
  }
  else {
    for ( ; ; failnum ++) {
      testMapSet (&actgrafdat, domntab);

      fiArm (failnum);
      o = kgraphMapBd (&actgrafdat, &paradat);
      if (fiDisarm () == 0) {                     /* No allocation left to fail */
        if (o != 0)
          chekval = 2;
        break;
      }
      if (o == 0) {
        chekval = 3;
        break;
      }
    }
    if ((chekval == 0) && (failnum < 2))          /* The band graph and the flag array, at least */
      chekval = 4;
  }

  stratExit   (paradat.stratorg);                 /* Free everything before reporting, for the leak checker */
  stratExit   (paradat.stratbnd);
  kgraphExit  (&actgrafdat);
  contextExit (&contdat);
  SCOTCH_archExit  (&archdat);
  SCOTCH_graphExit (&grafdat);
  free (edgetab);
  free (verttab);

  switch (chekval) {
    case 1 :
      SCOTCH_errorPrint ("main: the band strategy changed the number of parts from 2 to %ld and the method accepted it", (long) domnnbr);
      exit (EXIT_FAILURE);
    case 2 :
      SCOTCH_errorPrint ("main: cannot compute mapping");
      exit (EXIT_FAILURE);
    case 3 :
      SCOTCH_errorPrint ("main: failure of allocation %ld not reported", failnum);
      exit (EXIT_FAILURE);
    case 4 :
      SCOTCH_errorPrint ("main: only %ld allocations were made to fail", failnum);
      exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
