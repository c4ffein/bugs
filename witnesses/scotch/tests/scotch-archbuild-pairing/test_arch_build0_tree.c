/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds a decomposition-defined architecture from a target
**  graph with SCOTCH_archBuild0 (), and checks that the terminals are in
**  the domains where the recursive bipartitioning of the graph put their
**  vertices.
**
**  The target graph is a path, with edge loads that leave the
**  bipartitioning no choice: all loads are within a factor of two, so
**  that cutting one edge always costs less than cutting two, and the
**  middle edge of every interval has the largest load of the interval,
**  which is the cheapest to cut (a heavy edge of a target graph is a
**  long distance). Every part is then an interval of the path, and so
**  must be the set of terminals of every domain of the architecture,
**  from the first domain down to the terminal domains.
**
**  Usage: test_arch_build0_tree vertnbr baseval
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

#define VERTMAX                     64

static SCOTCH_Num   baseval;                      /* Base value of the graph            */
static SCOTCH_Num   vertnbr;                      /* Number of vertices of the path     */
static int          flagtab[VERTMAX];             /* Vertices found in terminal domains */

/* This routine gives the middle edge of an interval
** of the path the largest load of the interval, and
** goes on with the two halves.
*/

static
void
testPathLoad (
const SCOTCH_Num            vertmin,              /* First vertex of interval          */
const SCOTCH_Num            vertnnd,              /* After-last vertex of interval     */
const SCOTCH_Num            edloval,              /* Load of the middle edge           */
SCOTCH_Num * const          loadtab)              /* Load of edge (vertnum, vertnum+1) */
{
  SCOTCH_Num          vertmed;

  if ((vertnnd - vertmin) < 2)
    return;

  vertmed = vertmin + (vertnnd - vertmin) / 2;
  loadtab[vertmed - 1] = edloval;
  testPathLoad (vertmin, vertmed, edloval - 15, loadtab);
  testPathLoad (vertmed, vertnnd, edloval - 15, loadtab);
}

/* This routine visits the domains of the architecture
** under the given one. It records the vertices of the
** terminal domains, and checks that the vertices of
** the domain are consecutive vertices of the path.
** It returns the number of terminals of the domain,
** and their smallest and largest vertices.
*/

static
SCOTCH_Num
testDomWalk (
SCOTCH_Arch * const         archptr,
const SCOTCH_ArchDom *      domnptr,
SCOTCH_Num * const          vminptr,
SCOTCH_Num * const          vmaxptr)
{
  SCOTCH_ArchDom      domntab[2];
  SCOTCH_Num          termtab[2];
  SCOTCH_Num          vmintab[2];
  SCOTCH_Num          vmaxtab[2];
  SCOTCH_Num          termnbr;
  int                 i;

  switch (SCOTCH_archDomBipart (archptr, domnptr, &domntab[0], &domntab[1])) {
    case 0 :                                      /* Domain has two subdomains */
      break;
    case 1 :                                      /* Terminal domain: its number is the number of its vertex */
      *vminptr =
      *vmaxptr = SCOTCH_archDomNum (archptr, domnptr) - baseval;
      if ((*vminptr < 0) || (*vminptr >= vertnbr)) {
        SCOTCH_errorPrint ("main: a terminal domain has number %ld, which is not a vertex of the graph",
                           (long) (*vminptr + baseval));
        exit (EXIT_FAILURE);
      }
      if (flagtab[*vminptr] ++ != 0) {
        SCOTCH_errorPrint ("main: two terminal domains have number %ld", (long) (*vminptr + baseval));
        exit (EXIT_FAILURE);
      }
      return (1);
    default :
      SCOTCH_errorPrint ("main: cannot bipartition domain");
      exit (EXIT_FAILURE);
  }

  for (i = 0; i < 2; i ++)
    termtab[i] = testDomWalk (archptr, &domntab[i], &vmintab[i], &vmaxtab[i]);
  termnbr  = termtab[0] + termtab[1];
  *vminptr = (vmintab[0] < vmintab[1]) ? vmintab[0] : vmintab[1];
  *vmaxptr = (vmaxtab[0] > vmaxtab[1]) ? vmaxtab[0] : vmaxtab[1];

  if (SCOTCH_archDomSize (archptr, domnptr) != termnbr) {
    SCOTCH_errorPrint ("main: a domain of size %ld has %ld terminals",
                       (long) SCOTCH_archDomSize (archptr, domnptr), (long) termnbr);
    exit (EXIT_FAILURE);
  }
  if ((*vmaxptr - *vminptr + 1) != termnbr) {     /* Not an interval of the path */
    SCOTCH_errorPrint ("main: a domain of %ld terminals holds vertices %ld and %ld of the path, which are not %ld consecutive vertices (its subdomains: vertices %ld to %ld, and %ld to %ld)",
                       (long) termnbr, (long) (*vminptr + baseval), (long) (*vmaxptr + baseval), (long) termnbr,
                       (long) (vmintab[0] + baseval), (long) (vmaxtab[0] + baseval),
                       (long) (vmintab[1] + baseval), (long) (vmaxtab[1] + baseval));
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
  SCOTCH_Num          edlotab[2 * VERTMAX];
  SCOTCH_Num          loadtab[VERTMAX];
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenbr;
  SCOTCH_Num          vertmin;
  SCOTCH_Num          vertmax;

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

  testPathLoad (0, vertnbr, 190, loadtab);        /* Loads from 190 down to 100 at most */
  for (vertnum = 0, edgenbr = 0; vertnum < vertnbr; vertnum ++) { /* Build the path */
    verttab[vertnum] = edgenbr + baseval;
    if (vertnum > 0) {
      edgetab[edgenbr]    = vertnum - 1 + baseval;
      edlotab[edgenbr ++] = loadtab[vertnum - 1];
    }
    if (vertnum < (vertnbr - 1)) {
      edgetab[edgenbr]    = vertnum + 1 + baseval;
      edlotab[edgenbr ++] = loadtab[vertnum];
    }
  }
  verttab[vertnbr] = edgenbr + baseval;

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, baseval, vertnbr, verttab, NULL, NULL, NULL, edgenbr, edgetab, edlotab) != 0) {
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
  SCOTCH_randomReset ();
  if (SCOTCH_archBuild0 (&archdat, &grafdat, 0, NULL, &stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot build architecture");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_archDomFrst (&archdat, &domndat) != 0) {
    SCOTCH_errorPrint ("main: cannot get first domain");
    exit (EXIT_FAILURE);
  }
  if (testDomWalk (&archdat, &domndat, &vertmin, &vertmax) != vertnbr) {
    SCOTCH_errorPrint ("main: the first domain does not hold the %ld vertices of the graph", (long) vertnbr);
    exit (EXIT_FAILURE);
  }

  SCOTCH_stratExit (&stradat);
  SCOTCH_archExit  (&archdat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
