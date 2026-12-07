/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a decomposition-defined architecture with
**  SCOTCH_archBuild0 () from a target graph whose base value is given,
**  all the vertices of the graph being terminals, and checks that the
**  architecture has one terminal domain per vertex, which bears the
**  number of the vertex, and that the distance between two terminals is
**  the distance between their vertices in the graph.
**
**  The target graph is a path without edge loads: the distance between
**  vertices i and j is |i - j|.
**
**  The bipartitioning strategy is the default one of SCOTCH_archBuild0 ()
**  without its multilevel method, which is not what is tested here.
**
**  Usage: test_arch_build0_base vertnbr baseval
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define VERTMAX                     64

static SCOTCH_Num   baseval;                      /* Base value of the graph            */
static SCOTCH_Num   vertnbr;                      /* Number of vertices of the path     */
static int          flagtab[VERTMAX];             /* Vertices found in terminal domains */
static SCOTCH_ArchDom termtab[VERTMAX];           /* Terminal domain of each vertex     */

/* This routine visits the domains of the architecture
** under the given one, and records the terminal domain
** of each vertex. It returns the number of terminals of
** the domain.
*/

static
SCOTCH_Num
testDomWalk (
SCOTCH_Arch * const         archptr,
const SCOTCH_ArchDom *      domnptr)
{
  SCOTCH_ArchDom      domntab[2];
  SCOTCH_Num          termnbr;
  SCOTCH_Num          vertnum;

  switch (SCOTCH_archDomBipart (archptr, domnptr, &domntab[0], &domntab[1])) {
    case 0 :                                      /* Domain has two subdomains */
      break;
    case 1 :                                      /* Terminal domain: its number is the number of its vertex */
      vertnum = SCOTCH_archDomNum (archptr, domnptr) - baseval;
      if ((vertnum < 0) || (vertnum >= vertnbr)) {
        SCOTCH_errorPrint ("main: a terminal domain has number %ld, which is not a vertex of the graph",
                           (long) (vertnum + baseval));
        exit (EXIT_FAILURE);
      }
      if (flagtab[vertnum] ++ != 0) {
        SCOTCH_errorPrint ("main: two terminal domains have number %ld", (long) (vertnum + baseval));
        exit (EXIT_FAILURE);
      }
      termtab[vertnum] = *domnptr;
      return (1);
    default :
      SCOTCH_errorPrint ("main: cannot bipartition domain");
      exit (EXIT_FAILURE);
  }

  termnbr = testDomWalk (archptr, &domntab[0]) + testDomWalk (archptr, &domntab[1]);
  if (SCOTCH_archDomSize (archptr, domnptr) != termnbr) {
    SCOTCH_errorPrint ("main: a domain of size %ld has %ld terminals",
                       (long) SCOTCH_archDomSize (archptr, domnptr), (long) termnbr);
    exit (EXIT_FAILURE);
  }

  return (termnbr);
}

/*********************/
/*                   */
/* The main routine. */
/*                   */
/*********************/

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  SCOTCH_Strat        stradat;
  SCOTCH_ArchDom      domndat;
  SCOTCH_Num          verttab[VERTMAX + 1];
  SCOTCH_Num          edgetab[2 * VERTMAX];
  SCOTCH_Num          vertnum;
  SCOTCH_Num          vertend;
  SCOTCH_Num          edgenbr;
  SCOTCH_Num          termnbr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s vertnbr baseval", argv[0]);
    exit (EXIT_FAILURE);
  }
  vertnbr = (SCOTCH_Num) atol (argv[1]);
  baseval = (SCOTCH_Num) atol (argv[2]);
  if ((vertnbr < 2) || (vertnbr > VERTMAX) || (baseval < 0)) {
    SCOTCH_errorPrint ("main: invalid parameters");
    exit (EXIT_FAILURE);
  }

  for (vertnum = 0, edgenbr = 0; vertnum < vertnbr; vertnum ++) { /* Build the path */
    verttab[vertnum] = edgenbr + baseval;
    if (vertnum > 0)
      edgetab[edgenbr ++] = vertnum - 1 + baseval;
    if (vertnum < (vertnbr - 1))
      edgetab[edgenbr ++] = vertnum + 1 + baseval;
  }
  verttab[vertnbr] = edgenbr + baseval;

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, baseval, vertnbr, verttab, NULL, NULL, NULL, edgenbr, edgetab, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphCheck (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid graph");
    exit (EXIT_FAILURE);
  }

  if ((SCOTCH_archInit  (&archdat) != 0) ||
      (SCOTCH_stratInit (&stradat) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratGraphBipart (&stradat, "(h{pass=10}f{move=100,bal=0.05})(/((load0=load)|(load0=0))?x;)") != 0) {
    SCOTCH_errorPrint ("main: cannot set strategy");
    exit (EXIT_FAILURE);
  }
  SCOTCH_randomReset ();
  if (SCOTCH_archBuild0 (&archdat, &grafdat, 0, NULL, &stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot build architecture");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_archDomFrst (&archdat, &domndat) != 0) { /* All the terminals, from the first domain down */
    SCOTCH_errorPrint ("main: cannot get first domain");
    exit (EXIT_FAILURE);
  }
  termnbr = testDomWalk (&archdat, &domndat);
  if ((termnbr != vertnbr) ||
      (SCOTCH_archSize (&archdat) != vertnbr)) {
    SCOTCH_errorPrint ("main: the architecture built from a graph of %ld vertices (base %ld) has %ld terminals, of which %ld are in its first domain",
                       (long) vertnbr, (long) baseval, (long) SCOTCH_archSize (&archdat), (long) termnbr);
    exit (EXIT_FAILURE);
  }

  for (vertnum = 0; vertnum < vertnbr; vertnum ++) { /* Every vertex has its terminal by now: their distances */
    for (vertend = 0; vertend < vertnbr; vertend ++) {
      SCOTCH_Num          distval;

      distval = SCOTCH_archDomDist (&archdat, &termtab[vertnum], &termtab[vertend]);
      if (distval != ((vertnum > vertend) ? (vertnum - vertend) : (vertend - vertnum))) {
        SCOTCH_errorPrint ("main: the distance between terminals %ld and %ld is %ld",
                           (long) (vertnum + baseval), (long) (vertend + baseval), (long) distval);
        exit (EXIT_FAILURE);
      }
    }
  }

  SCOTCH_stratExit (&stradat);
  SCOTCH_archExit  (&archdat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
