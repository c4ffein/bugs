/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test sets a mapping or an ordering strategy from the given
**  string, which is one method the work of which is done by the
**  strategies it has as parameters (recursive bipartitioning,
**  multilevel, nested dissection), and uses it on a graph.
**
**  When some of these parameters are not given, the method must not
**  return, as a success, the result of doing nothing. Either the
**  string is refused, or the computation fails, or it does what the
**  method is for:
**    map   : every vertex is in one of the parts, and no part is empty
**    order : the ordering is a permutation, and the graph has been
**            dissected: two parts and their separator at least, that
**            is, three column blocks
**
**  Usage: test_strat_method_alone map|order graph_file strategy
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

#define PARTNBR                     4

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Graph        grafdat;
  SCOTCH_Strat        stradat;
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          partnum;
  SCOTCH_Num          cblknbr;
  SCOTCH_Num *        parttab;                    /* Part array, or permutation */
  SCOTCH_Num *        peritab;
  SCOTCH_Num *        rangtab;
  SCOTCH_Num *        treetab;
  SCOTCH_Num          loadtab[PARTNBR];
  FILE *              fileptr;
  int                 ordeval;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 4) ||
      ((strcmp (argv[1], "map") != 0) && (strcmp (argv[1], "order") != 0))) {
    SCOTCH_errorPrint ("usage: %s map|order graph_file strategy", argv[0]);
    exit (EXIT_FAILURE);
  }
  ordeval = (strcmp (argv[1], "order") == 0);

  if (SCOTCH_graphInit (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[2], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphLoad (&grafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);
  SCOTCH_graphData (&grafdat, &baseval, &vertnbr, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
  if (vertnbr < (4 * PARTNBR)) {
    SCOTCH_errorPrint ("main: graph too small");
    exit (EXIT_FAILURE);
  }

  parttab = malloc (vertnbr       * sizeof (SCOTCH_Num));
  peritab = malloc (vertnbr       * sizeof (SCOTCH_Num));
  rangtab = malloc ((vertnbr + 1) * sizeof (SCOTCH_Num));
  treetab = malloc (vertnbr       * sizeof (SCOTCH_Num));
  if ((parttab == NULL) || (peritab == NULL) || (rangtab == NULL) || (treetab == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  memset (parttab, ~0, vertnbr * sizeof (SCOTCH_Num));
  memset (peritab, ~0, vertnbr * sizeof (SCOTCH_Num));

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  o = (ordeval != 0)                              /* Error messages are expected if the string is refused */
      ? SCOTCH_stratGraphOrder (&stradat, argv[3])
      : SCOTCH_stratGraphMap   (&stradat, argv[3]);
  if (o == 0) {
    cblknbr = 0;
    SCOTCH_randomReset ();
    o = (ordeval != 0)                            /* Error messages are expected if the strategy cannot be used */
        ? SCOTCH_graphOrder (&grafdat, &stradat, parttab, peritab, &cblknbr, rangtab, treetab)
        : SCOTCH_graphPart  (&grafdat, PARTNBR, &stradat, parttab);
  }

  if ((o == 0) && (ordeval == 0)) {               /* If a partition is said to be computed */
    memset (loadtab, 0, PARTNBR * sizeof (SCOTCH_Num));
    for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
      if ((parttab[vertnum] < 0) || (parttab[vertnum] >= PARTNBR)) {
        SCOTCH_errorPrint ("main: strategy \"%s\" computes a partition, but vertex %ld is in part %ld, out of %d parts",
                           argv[3], (long) (vertnum + baseval), (long) parttab[vertnum], PARTNBR);
        exit (EXIT_FAILURE);
      }
      loadtab[parttab[vertnum]] ++;
    }
    for (partnum = 0; partnum < PARTNBR; partnum ++) {
      if (loadtab[partnum] == 0) {
        SCOTCH_errorPrint ("main: strategy \"%s\" computes a partition of %ld vertices in %d parts, but part %ld is empty (part sizes: %ld, %ld, %ld, %ld)",
                           argv[3], (long) vertnbr, PARTNBR, (long) partnum,
                           (long) loadtab[0], (long) loadtab[1], (long) loadtab[2], (long) loadtab[3]);
        exit (EXIT_FAILURE);
      }
    }
  }
  if ((o == 0) && (ordeval != 0)) {               /* If an ordering is said to be computed */
    for (vertnum = 0; vertnum < vertnbr; vertnum ++) {
      SCOTCH_Num          permval;

      permval = parttab[vertnum];
      if ((permval < baseval) || (permval >= (baseval + vertnbr)) ||
          (peritab[permval - baseval] != (vertnum + baseval))) {
        SCOTCH_errorPrint ("main: strategy \"%s\" does not yield a permutation (index of vertex %ld is %ld)",
                           argv[3], (long) (vertnum + baseval), (long) permval);
        exit (EXIT_FAILURE);
      }
    }
    if (cblknbr < 3) {
      SCOTCH_errorPrint ("main: strategy \"%s\" computes an ordering of %ld vertices, but the graph is not dissected (%ld column block)",
                         argv[3], (long) vertnbr, (long) cblknbr);
      exit (EXIT_FAILURE);
    }
  }

  free (treetab);
  free (rangtab);
  free (peritab);
  free (parttab);
  SCOTCH_stratExit (&stradat);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
