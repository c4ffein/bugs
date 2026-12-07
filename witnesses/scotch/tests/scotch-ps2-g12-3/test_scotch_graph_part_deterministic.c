/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test partitions a graph several times, in contexts that all
**  have the deterministic option set and differ by their number of
**  threads only, and checks that all the partitions are the same.
**
**  Usage: test_scotch_graph_part_deterministic graph_file nparts map|ovl nthreads [strategy]
**    map : partition without overlap (SCOTCH_graphPart); without
**          a strategy string, the one built for recursive
**          bipartitioning (SCOTCH_STRATRECURSIVE)
**    ovl : partition with overlap (SCOTCH_graphPartOvl)
**    nthreads : the partition is computed with 1 thread, then with
**               nthreads threads
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

/* This routine computes the partition of the given
** graph in a deterministic context of the given
** number of threads, the pseudo-random generator
** of which is in its initial state.
** It returns:
** - void  : in all cases. It exits on error.
*/

static
void
testPart (
SCOTCH_Graph * const        grafptr,
const SCOTCH_Num            partnbr,
const int                   ovlpval,
const char * const          straptr,
const int                   thrdnbr,
SCOTCH_Num * const          parttab)
{
  SCOTCH_Context      contdat;
  SCOTCH_Graph        cgrfdat;                    /* Context graph */
  SCOTCH_Strat        stradat;
  int                 o;

  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("testPart: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (straptr != NULL)
    o = (ovlpval != 0) ? SCOTCH_stratGraphPartOvl (&stradat, straptr)
                       : SCOTCH_stratGraphMap     (&stradat, straptr);
  else
    o = (ovlpval != 0) ? 0
                       : SCOTCH_stratGraphMapBuild (&stradat, SCOTCH_STRATRECURSIVE, partnbr, 0.05);
  if (o != 0) {
    SCOTCH_errorPrint ("testPart: invalid strategy");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_contextInit (&contdat) != 0) {
    SCOTCH_errorPrint ("testPart: cannot initialize context");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_contextOptionSetNum (&contdat, SCOTCH_OPTIONNUMDETERMINISTIC, 1) != 0) {
    SCOTCH_errorPrint ("testPart: cannot set deterministic option");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_contextRandomClone (&contdat) != 0) { /* Context has its own pseudo-random generator */
    SCOTCH_errorPrint ("testPart: cannot clone random generator");
    exit (EXIT_FAILURE);
  }
  SCOTCH_contextRandomReset (&contdat);           /* Which starts from the same state at every call */
  if (SCOTCH_contextThreadSpawn (&contdat, thrdnbr, NULL) != 0) {
    SCOTCH_errorPrint ("testPart: cannot spawn threads");
    exit (EXIT_FAILURE);
  }
  if ((SCOTCH_graphInit (&cgrfdat) != 0) ||
      (SCOTCH_contextBindGraph (&contdat, grafptr, &cgrfdat) != 0)) {
    SCOTCH_errorPrint ("testPart: cannot bind context");
    exit (EXIT_FAILURE);
  }

  o = (ovlpval != 0) ? SCOTCH_graphPartOvl (&cgrfdat, partnbr, &stradat, parttab)
                     : SCOTCH_graphPart    (&cgrfdat, partnbr, &stradat, parttab);
  if (o != 0) {
    SCOTCH_errorPrint ("testPart: cannot compute partition");
    exit (EXIT_FAILURE);
  }

  SCOTCH_graphExit   (&cgrfdat);                  /* Free the context graph before its bound context */
  SCOTCH_contextExit (&contdat);
  SCOTCH_stratExit   (&stradat);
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
  SCOTCH_Num          partnbr;
  SCOTCH_Num *        parttab;                    /* Partition computed with one thread */
  SCOTCH_Num *        parttb2;                    /* Partition computed with several    */
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num          diffnbr;
  int                 ovlpval;
  int                 thrdnbr;
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if ((argc < 5) || (argc > 6) ||
      ((strcmp (argv[3], "map") != 0) && (strcmp (argv[3], "ovl") != 0))) {
    SCOTCH_errorPrint ("usage: %s graph_file nparts map|ovl nthreads [strategy]", argv[0]);
    exit (EXIT_FAILURE);
  }
  if ((partnbr = (SCOTCH_Num) atoi (argv[2])) < 1) {
    SCOTCH_errorPrint ("main: invalid number of parts (\"%s\")", argv[2]);
    exit (EXIT_FAILURE);
  }
  ovlpval = (strcmp (argv[3], "ovl") == 0);
  if ((thrdnbr = atoi (argv[4])) < 2) {
    SCOTCH_errorPrint ("main: invalid number of threads (\"%s\")", argv[4]);
    exit (EXIT_FAILURE);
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

  SCOTCH_graphSize (&grafdat, &vertnbr, NULL);

  if (((parttab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) ||
      ((parttb2 = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  testPart (&grafdat, partnbr, ovlpval, (argc == 6) ? argv[5] : NULL, 1,       parttab);
  testPart (&grafdat, partnbr, ovlpval, (argc == 6) ? argv[5] : NULL, thrdnbr, parttb2);

  for (vertnum = 0, diffnbr = 0; vertnum < vertnbr; vertnum ++) {
    if (parttb2[vertnum] != parttab[vertnum])
      diffnbr ++;
  }
  if (diffnbr != 0) {
    SCOTCH_errorPrint ("main: partitions computed with 1 and %d threads differ for %ld vertices out of %ld",
                       thrdnbr, (long) diffnbr, (long) vertnbr);
    exit (EXIT_FAILURE);
  }

  free (parttb2);
  free (parttab);
  SCOTCH_graphExit (&grafdat);

  exit (EXIT_SUCCESS);
}
