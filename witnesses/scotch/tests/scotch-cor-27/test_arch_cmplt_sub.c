/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds, for complete graphs of every size from 2 to
**  SIZEMAX, the sub-architecture made of all of their vertices, and
**  walks its recursive bipartitioning tree. That tree is the image of
**  the matchings computed by the complete graph matcher.
**
**  It checks that every domain is the union of its two subdomains, that
**  every vertex is the terminal of exactly one domain, and that the
**  vertex which the matching of an odd number of vertices leaves alone
**  is mated at the next level: the matcher alternates the end it starts
**  from, so that a single vertex is never the sibling of a domain of
**  more than two vertices.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define SIZEMAX                     40

static SCOTCH_Num           sizeval;              /* Size of current complete graph  */
static int                  flagtab[SIZEMAX];     /* Terminals found in current tree */

static
SCOTCH_Num
domnWalk (
SCOTCH_Arch * const           archptr,
const SCOTCH_ArchDom * const  domnptr)
{
  SCOTCH_ArchDom      domntab[2];
  SCOTCH_Num          domnsiz;
  SCOTCH_Num          sonssiz[2];
  SCOTCH_Num          termnum;

  domnsiz = SCOTCH_archDomSize (archptr, domnptr);
  if (domnsiz < 1) {
    SCOTCH_errorPrint ("main: complete graph of %ld vertices: empty domain", (long) sizeval);
    exit (EXIT_FAILURE);
  }

  if (domnsiz == 1) {                             /* Terminal domain */
    termnum = SCOTCH_archDomNum (archptr, domnptr);
    if ((termnum < 0) || (termnum >= sizeval) || (flagtab[termnum] != 0)) {
      SCOTCH_errorPrint ("main: complete graph of %ld vertices: invalid or repeated terminal %ld", (long) sizeval, (long) termnum);
      exit (EXIT_FAILURE);
    }
    flagtab[termnum] = 1;
    return (1);
  }

  if (SCOTCH_archDomBipart (archptr, domnptr, &domntab[0], &domntab[1]) != 0) {
    SCOTCH_errorPrint ("main: complete graph of %ld vertices: cannot bipartition a domain of %ld vertices", (long) sizeval, (long) domnsiz);
    exit (EXIT_FAILURE);
  }
  sonssiz[0] = SCOTCH_archDomSize (archptr, &domntab[0]);
  sonssiz[1] = SCOTCH_archDomSize (archptr, &domntab[1]);
  if ((sonssiz[0] + sonssiz[1]) != domnsiz) {
    SCOTCH_errorPrint ("main: complete graph of %ld vertices: domain of %ld vertices split into %ld and %ld", (long) sizeval, (long) domnsiz, (long) sonssiz[0], (long) sonssiz[1]);
    exit (EXIT_FAILURE);
  }
  if (((sonssiz[0] == 1) && (sonssiz[1] > 2)) ||  /* A vertex left alone twice in a row */
      ((sonssiz[1] == 1) && (sonssiz[0] > 2))) {
    SCOTCH_errorPrint ("main: complete graph of %ld vertices: single vertex %ld paired with a domain of %ld vertices", (long) sizeval,
                       (long) SCOTCH_archDomNum (archptr, &domntab[(sonssiz[0] == 1) ? 0 : 1]), (long) sonssiz[(sonssiz[0] == 1) ? 1 : 0]);
    exit (EXIT_FAILURE);
  }

  if ((domnWalk (archptr, &domntab[0]) != sonssiz[0]) ||
      (domnWalk (archptr, &domntab[1]) != sonssiz[1])) {
    SCOTCH_errorPrint ("main: complete graph of %ld vertices: invalid subdomain size", (long) sizeval);
    exit (EXIT_FAILURE);
  }

  return (domnsiz);
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Arch         orgarchdat;
  SCOTCH_Arch         subarchdat;
  SCOTCH_ArchDom      domndat;
  SCOTCH_Num          vnumtab[SIZEMAX];
  SCOTCH_Num          vnumnum;

  SCOTCH_errorProg (argv[0]);

  if (argc != 1) {
    SCOTCH_errorPrint ("usage: %s", argv[0]);
    exit (EXIT_FAILURE);
  }

  for (vnumnum = 0; vnumnum < SIZEMAX; vnumnum ++)
    vnumtab[vnumnum] = vnumnum;

  for (sizeval = 2; sizeval <= SIZEMAX; sizeval ++) {
    if ((SCOTCH_archInit (&orgarchdat) != 0) ||
        (SCOTCH_archInit (&subarchdat) != 0)) {
      SCOTCH_errorPrint ("main: cannot initialize architectures");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_archCmplt (&orgarchdat, sizeval) != 0) {
      SCOTCH_errorPrint ("main: cannot create complete graph architecture");
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_archSub (&subarchdat, &orgarchdat, sizeval, vnumtab) != 0) {
      SCOTCH_errorPrint ("main: complete graph of %ld vertices: cannot create sub-architecture", (long) sizeval);
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_archSize (&subarchdat) != sizeval) {
      SCOTCH_errorPrint ("main: complete graph of %ld vertices: invalid sub-architecture size", (long) sizeval);
      exit (EXIT_FAILURE);
    }

    memset (flagtab, 0, sizeof (flagtab));
    if (SCOTCH_archDomFrst (&subarchdat, &domndat) != 0) {
      SCOTCH_errorPrint ("main: complete graph of %ld vertices: cannot get first domain", (long) sizeval);
      exit (EXIT_FAILURE);
    }
    if (domnWalk (&subarchdat, &domndat) != sizeval) {
      SCOTCH_errorPrint ("main: complete graph of %ld vertices: invalid first domain size", (long) sizeval);
      exit (EXIT_FAILURE);
    }

    SCOTCH_archExit (&subarchdat);
    SCOTCH_archExit (&orgarchdat);
  }

  exit (EXIT_SUCCESS);
}
