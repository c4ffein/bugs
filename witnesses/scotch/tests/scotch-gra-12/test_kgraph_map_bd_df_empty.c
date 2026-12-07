/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls kgraphMapBd(), the k-way band method, with the
**  diffusion method as its band strategy, on a mapping that has empty
**  parts, with a given number of threads.
**
**  The graph is a square grid and the target is the complete graph
**  with four vertices. The mapping has four domains; the vertices of
**  the upper half of the grid are in the first one, the vertices of
**  the lower half in the second one, and the last two are empty. The
**  band graph holds all the rows of the grid but the first two and the
**  last two. Its anchors of the empty parts have no neighbors, and the
**  diffusion method cannot be used: the threads that run it must all
**  give up, and the method must return, leaving the mapping as it
**  was.
**
**  This is done several times with the same threads. What is checked
**  is that every call returns, with success and with a consistent
**  mapping. A deadlock of the threads is for the time limit of the
**  test to tell.
**
**  With two threads, the first one handles the anchors of the two
**  parts that have vertices and the second one the anchors of the
**  empty parts. The band graph is made large so that the first thread
**  is still initializing its half of the diffusion arrays when the
**  second one gives up: should the latter not wait for the former at
**  the two barriers that precede the diffusion passes, this order
**  makes the first thread wait for ever at the end of the method.
**
**  Usage: test_kgraph_map_bd_df_empty width thrdnbr passnbr
**    passnbr : number of calls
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

#define DOMNNBR                     4

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  SCOTCH_Context      contdat;
  Kgraph              actgrafdat;
  KgraphMapBdParam    paradat;
  ArchDom             domntab[DOMNNBR];
  SCOTCH_Num *        verttab;
  SCOTCH_Num *        edgetab;
  SCOTCH_Num          widtnbr;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenbr;
  Anum                domnnum;
  int                 thrdnbr;
  int                 passnbr;
  int                 passnum;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 4) ||
      ((widtnbr = (SCOTCH_Num) atol (argv[1])) < 8) ||
      ((thrdnbr = atoi (argv[2])) < 1) ||
      ((passnbr = atoi (argv[3])) < 1)) {
    SCOTCH_errorPrint ("usage: %s width thrdnbr passnbr", argv[0]);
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
  if (SCOTCH_archCmplt (&archdat, DOMNNBR) != 0) {
    SCOTCH_errorPrint ("main: cannot build architecture");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_contextInit (&contdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_contextThreadSpawn (&contdat, thrdnbr, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot spawn threads");
    exit (EXIT_FAILURE);
  }

  if (kgraphInit (&actgrafdat, (Graph *) &grafdat, (Arch *) &archdat, NULL, 0, NULL, 1, 0, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mapping graph");
    exit (EXIT_FAILURE);
  }
  actgrafdat.contptr = (Context *) &contdat;
  if (mapAlloc (&actgrafdat.m) != 0) {
    SCOTCH_errorPrint ("main: cannot allocate mapping");
    exit (EXIT_FAILURE);
  }
  for (domnnum = 0; domnnum < DOMNNBR; domnnum ++) {
    if (archDomTerm (actgrafdat.m.archptr, &domntab[domnnum], domnnum) != 0) {
      SCOTCH_errorPrint ("main: cannot get terminal domain");
      exit (EXIT_FAILURE);
    }
  }

  paradat.distmax  = (INT) (widtnbr / 2 - 2);     /* All the rows but the first two and the last two are in the band graph */
  paradat.stratbnd = stratInit (&kgraphmapststratab, "d{pass=10}");
  paradat.stratorg = stratInit (&kgraphmapststratab, "");
  if ((paradat.stratbnd == NULL) || (paradat.stratorg == NULL)) {
    SCOTCH_errorPrint ("main: cannot build strategies");
    exit (EXIT_FAILURE);
  }

  for (passnum = 0; passnum < passnbr; passnum ++) {
    actgrafdat.m.domnnbr = DOMNNBR;               /* Parts 2 and 3 are empty */
    for (domnnum = 0; domnnum < DOMNNBR; domnnum ++)
      actgrafdat.m.domntab[domnnum] = domntab[domnnum];
    for (vertnum = 0; vertnum < vertnbr; vertnum ++)
      actgrafdat.m.parttax[actgrafdat.s.baseval + vertnum] = ((vertnum / widtnbr) < (widtnbr / 2)) ? 0 : 1;
    kgraphFron (&actgrafdat);
    kgraphCost (&actgrafdat);

    if (kgraphMapBd (&actgrafdat, &paradat) != 0) {
      SCOTCH_errorPrint ("main: cannot compute mapping");
      exit (EXIT_FAILURE);
    }
    if (kgraphCheck (&actgrafdat) != 0) {
      SCOTCH_errorPrint ("main: inconsistent mapping");
      exit (EXIT_FAILURE);
    }
  }

  stratExit   (paradat.stratorg);
  stratExit   (paradat.stratbnd);
  kgraphExit  (&actgrafdat);
  SCOTCH_contextExit (&contdat);
  SCOTCH_archExit    (&archdat);
  SCOTCH_graphExit   (&grafdat);
  free (edgetab);
  free (verttab);

  exit (EXIT_SUCCESS);
}
