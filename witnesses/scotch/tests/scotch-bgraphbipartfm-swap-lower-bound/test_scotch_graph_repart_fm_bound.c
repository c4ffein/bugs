/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test repartitions a small graph in two, without any load
**  imbalance tolerance ("bal=0"), first by greedy graph growing alone
**  ("h"), then by greedy graph growing refined by the Fiduccia-Mattheyses
**  method ("hf"), and compares the loads of the first part.
**
**  The graph has 6 vertices of irregular loads, of sum 20: each part
**  should weigh 10.  Its vertices have migration costs with respect to an
**  old partition, which is what gives external gains to the vertices of
**  the bipartition graph and makes the refinement consider the exchange
**  of the two parts as a whole.
**
**  Without tolerance, the refinement only accepts what keeps the load of
**  the first part between its target and its value before refinement:
**  it can reduce the imbalance it is given, not carry it over to the
**  other side.  This is checked whenever "h" yields a partition with cut
**  edges, since the refinement starts anew from a partition without any.
**  As the result of "h" depends on its random seed vertex, the test is
**  run on one thread, for several seeds.
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define VERTNBR                     6
#define EDGENBR                     6             /* Number of edges, not arcs */
#define SEEDNBR                     16

static const SCOTCH_Num     edgedat[EDGENBR][2] = { { 0, 2 }, { 1, 4 }, { 2, 3 }, { 3, 4 }, { 3, 5 }, { 4, 5 } };
static const SCOTCH_Num     velotab[VERTNBR]    = { 6, 6, 1, 1, 2, 4 }; /* Vertex loads           */
static const SCOTCH_Num     vmlotab[VERTNBR]    = { 2, 3, 3, 1, 2, 3 }; /* Vertex migration costs */
static const SCOTCH_Num     parodat[VERTNBR]    = { 0, 0, 0, 0, 0, 0 }; /* Old partition          */

static
void
testPart (
SCOTCH_Graph * const        grafptr,
const SCOTCH_Num            seedval,
const char * const          straptr,
SCOTCH_Num * const          load0ptr,             /*+ Load of first part  +*/
SCOTCH_Num * const          cutptr)               /*+ Number of cut edges +*/
{
  SCOTCH_Strat        stradat;
  SCOTCH_Num          parotab[VERTNBR];
  SCOTCH_Num          parttab[VERTNBR];
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgeidx;

  for (vertnum = 0; vertnum < VERTNBR; vertnum ++)
    parotab[vertnum] = parodat[vertnum];

  SCOTCH_randomSeed  (seedval);                   /* Same pseudo-random numbers for both strategies */
  SCOTCH_randomReset ();

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratGraphMap (&stradat, straptr) != 0) {
    SCOTCH_errorPrint ("main: cannot set strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphRepart (grafptr, 2, parotab, 2.0, vmlotab, &stradat, parttab) != 0) {
    SCOTCH_errorPrint ("main: cannot repartition graph");
    exit (EXIT_FAILURE);
  }
  SCOTCH_stratExit (&stradat);

  for (vertnum = 0, *load0ptr = 0; vertnum < VERTNBR; vertnum ++) {
    if ((parttab[vertnum] < 0) || (parttab[vertnum] > 1)) {
      SCOTCH_errorPrint ("main: invalid part");
      exit (EXIT_FAILURE);
    }
    if (parttab[vertnum] == 0)
      *load0ptr += velotab[vertnum];
  }
  for (edgeidx = 0, *cutptr = 0; edgeidx < EDGENBR; edgeidx ++) {
    if (parttab[edgedat[edgeidx][0]] != parttab[edgedat[edgeidx][1]])
      (*cutptr) ++;
  }
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Context      contdat;
  SCOTCH_Graph        grafdat;
  SCOTCH_Graph        cgrfdat;                    /* Graph bound to the context */
  SCOTCH_Num          verttab[VERTNBR + 1];
  SCOTCH_Num          edgetab[2 * EDGENBR];
  SCOTCH_Num          velosum;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenum;
  SCOTCH_Num          edgeidx;
  SCOTCH_Num          seedval;

  SCOTCH_errorProg (argv[0]);

  for (vertnum = 0, edgenum = 0, velosum = 0; vertnum < VERTNBR; vertnum ++) { /* Build the adjacency of each vertex */
    verttab[vertnum] = edgenum;
    velosum += velotab[vertnum];
    for (edgeidx = 0; edgeidx < EDGENBR; edgeidx ++) {
      if (edgedat[edgeidx][0] == vertnum)
        edgetab[edgenum ++] = edgedat[edgeidx][1];
      if (edgedat[edgeidx][1] == vertnum)
        edgetab[edgenum ++] = edgedat[edgeidx][0];
    }
  }
  verttab[vertnum] = edgenum;

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, 0, VERTNBR, verttab, NULL, velotab, NULL, edgenum, edgetab, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphCheck (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid graph");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_contextInit (&contdat) != 0) {       /* One thread: the result of "h" must not depend on the number of cores */
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_contextThreadSpawn (&contdat, 1, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot set threads of context");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphInit (&cgrfdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize context graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_contextBindGraph (&contdat, &grafdat, &cgrfdat) != 0) {
    SCOTCH_errorPrint ("main: cannot bind graph to context");
    exit (EXIT_FAILURE);
  }

  for (seedval = 1; seedval <= SEEDNBR; seedval ++) {
    SCOTCH_Num          load0tab[2];              /* Load of first part before and after refinement */
    SCOTCH_Num          cuttab[2];
    SCOTCH_Num          load0min;
    SCOTCH_Num          load0max;

    testPart (&cgrfdat, seedval, "r{sep=h,bal=0}",  &load0tab[0], &cuttab[0]);
    testPart (&cgrfdat, seedval, "r{sep=hf,bal=0}", &load0tab[1], &cuttab[1]);

    if (cuttab[0] == 0)                           /* Without frontier, refinement starts from another partition */
      continue;

    load0min =                                    /* Interval between the target load and the load before refinement */
    load0max = velosum / 2;
    if (load0tab[0] < load0min)
      load0min = load0tab[0];
    if (load0tab[0] > load0max)
      load0max = load0tab[0];

    if ((load0tab[1] < load0min) || (load0tab[1] > load0max)) {
      SCOTCH_errorPrint ("main: refinement brought the load of the first part from %ld to %ld, across its target of %ld (seed %ld)",
                         (long) load0tab[0], (long) load0tab[1], (long) (velosum / 2), (long) seedval);
      exit (EXIT_FAILURE);
    }
  }

  SCOTCH_graphExit   (&cgrfdat);
  SCOTCH_contextExit (&contdat);
  SCOTCH_graphExit   (&grafdat);

  exit (EXIT_SUCCESS);
}
