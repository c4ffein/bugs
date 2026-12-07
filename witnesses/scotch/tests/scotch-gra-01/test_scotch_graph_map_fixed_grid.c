/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test maps a grid graph, some vertices of which are fixed, onto
**  a complete graph, and checks that the mapping is computed, that
**  every fixed vertex is on the terminal it was fixed to, and that
**  every other vertex is on a terminal of the target.
**
**  Usage: test_scotch_graph_map_fixed_grid width height nparts nfixed fixed_load
**    width, height : dimensions of the grid (a path when height is 1)
**    nparts        : number of vertices of the target
**    nfixed        : number of fixed vertices, spread evenly over the
**                    grid; fixed vertex i is fixed to terminal
**                    (i modulo nparts)
**    fixed_load    : load of each fixed vertex; the others have load 1
*/

#include <stdio.h>
#include <stdlib.h>

#include "scotch.h"

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Arch         archdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          xdimsiz;
  SCOTCH_Num          ydimsiz;
  SCOTCH_Num          partnbr;
  SCOTCH_Num          vfixnbr;
  SCOTCH_Num          vfixnum;
  SCOTCH_Num          vfixspc;                    /* Number of vertices from one fixed vertex to the next */
  SCOTCH_Num          vfixlod;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          edgenum;
  SCOTCH_Num *        verttab;
  SCOTCH_Num *        velotab;
  SCOTCH_Num *        edgetab;
  SCOTCH_Num *        parttab;

  SCOTCH_errorProg (argv[0]);

  if (argc != 6) {
    SCOTCH_errorPrint ("usage: %s width height nparts nfixed fixed_load", argv[0]);
    exit (EXIT_FAILURE);
  }
  xdimsiz = (SCOTCH_Num) atol (argv[1]);
  ydimsiz = (SCOTCH_Num) atol (argv[2]);
  partnbr = (SCOTCH_Num) atol (argv[3]);
  vfixnbr = (SCOTCH_Num) atol (argv[4]);
  vfixlod = (SCOTCH_Num) atol (argv[5]);
  vertnbr = xdimsiz * ydimsiz;
  if ((xdimsiz < 1) || (ydimsiz < 1) || (partnbr < 1) || (vfixnbr < 1) || (vfixnbr > vertnbr) || (vfixlod < 0)) {
    SCOTCH_errorPrint ("main: invalid parameters");
    exit (EXIT_FAILURE);
  }
  vfixspc = vertnbr / vfixnbr;

  if (((verttab = malloc ((vertnbr + 1) * sizeof (SCOTCH_Num))) == NULL) ||
      ((velotab = malloc (vertnbr       * sizeof (SCOTCH_Num))) == NULL) ||
      ((edgetab = malloc (vertnbr * 4   * sizeof (SCOTCH_Num))) == NULL) ||
      ((parttab = malloc (vertnbr       * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  for (vertnum = 0, edgenum = 0; vertnum < vertnbr; vertnum ++) { /* Build grid graph */
    SCOTCH_Num          xdimnum;
    SCOTCH_Num          ydimnum;

    xdimnum = vertnum % xdimsiz;
    ydimnum = vertnum / xdimsiz;
    verttab[vertnum] = edgenum;
    velotab[vertnum] = 1;
    parttab[vertnum] = -1;                        /* Vertex is not fixed */
    if (xdimnum > 0)
      edgetab[edgenum ++] = vertnum - 1;
    if (xdimnum < (xdimsiz - 1))
      edgetab[edgenum ++] = vertnum + 1;
    if (ydimnum > 0)
      edgetab[edgenum ++] = vertnum - xdimsiz;
    if (ydimnum < (ydimsiz - 1))
      edgetab[edgenum ++] = vertnum + xdimsiz;
  }
  verttab[vertnbr] = edgenum;

  for (vfixnum = 0; vfixnum < vfixnbr; vfixnum ++) { /* Set fixed vertices */
    velotab[vfixnum * vfixspc] = vfixlod;
    parttab[vfixnum * vfixspc] = vfixnum % partnbr;
  }

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphBuild (&grafdat, 0, vertnbr, verttab, NULL, velotab, NULL, edgenum, edgetab, NULL) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphCheck (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: invalid graph");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_archInit (&archdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_archCmplt (&archdat, partnbr) != 0) {
    SCOTCH_errorPrint ("main: cannot create architecture");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_graphMapFixed (&grafdat, &archdat, &stradat, parttab) != 0) {
    SCOTCH_errorPrint ("main: cannot compute mapping");
    exit (EXIT_FAILURE);
  }

  for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
    if (((vertnum % vfixspc) == 0) && ((vertnum / vfixspc) < vfixnbr)) { /* If fixed vertex */
      if (parttab[vertnum] != ((vertnum / vfixspc) % partnbr)) {
        SCOTCH_errorPrint ("main: fixed vertex %ld moved from terminal %ld to %ld",
                           (long) vertnum, (long) ((vertnum / vfixspc) % partnbr), (long) parttab[vertnum]);
        exit (EXIT_FAILURE);
      }
    }
    else if ((parttab[vertnum] < 0) || (parttab[vertnum] >= partnbr)) {
      SCOTCH_errorPrint ("main: invalid terminal %ld for vertex %ld",
                         (long) parttab[vertnum], (long) vertnum);
      exit (EXIT_FAILURE);
    }
  }

  SCOTCH_stratExit (&stradat);
  SCOTCH_archExit  (&archdat);
  SCOTCH_graphExit (&grafdat);
  free (parttab);
  free (edgetab);
  free (velotab);
  free (verttab);

  exit (EXIT_SUCCESS);
}
