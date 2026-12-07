/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks that the greedy graph growing bipartitioning method
**  (method "h" of the mapping strategies), when it is asked for several
**  tries, returns the best of them.
**
**  On a connected graph, each try of the method draws one random number,
**  its seed vertex, and grows part 1 from it. With one thread, the tries
**  of "h{pass=n}" are therefore the ones that n calls of "h{pass=1}"
**  perform one after the other, when the random generator starts from
**  the same state. The test computes the bipartitions of these n calls,
**  then the one of "h{pass=n}", and checks that the latter has the
**  smallest cut of the former and, among the ones of this cut, the
**  smallest load imbalance: this is what the method compares its tries
**  with.
**
**  Usage: test_scotch_graph_part_greedy_tries graph_file try_nbr seed
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

/* This routine bipartitions the graph with
** the greedy graph growing method, with the
** given number of tries, and computes the
** cut and the load imbalance of the result.
*/

static
void
testPart (
SCOTCH_Graph * const        grafptr,              /* Graph bound to the context   */
SCOTCH_Graph * const        orggrafptr,           /* Graph as loaded              */
const int                   passnbr,
SCOTCH_Num * const          parttab,
SCOTCH_Num * const          cutptr,               /* Load of cut edges            */
SCOTCH_Num * const          dltptr)               /* Load difference of the parts */
{
  SCOTCH_Strat        stradat;
  char                stratab[64];
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnbr;
  SCOTCH_Num          vertnum;
  SCOTCH_Num *        verttab;
  SCOTCH_Num *        vendtab;
  SCOTCH_Num *        velotab;
  SCOTCH_Num *        edgetab;
  SCOTCH_Num *        edlotab;
  SCOTCH_Num          cutval;
  SCOTCH_Num          dltval;

  sprintf (stratab, "r{sep=h{pass=%d}}", passnbr);
  if (SCOTCH_stratInit (&stradat) != 0) {
    SCOTCH_errorPrint ("testPart: cannot initialize strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_stratGraphMap (&stradat, stratab) != 0) {
    SCOTCH_errorPrint ("testPart: invalid strategy");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphPart (grafptr, 2, &stradat, parttab) != 0) {
    SCOTCH_errorPrint ("testPart: cannot partition graph");
    exit (EXIT_FAILURE);
  }
  SCOTCH_stratExit (&stradat);

  SCOTCH_graphData (orggrafptr, &baseval, &vertnbr, &verttab, &vendtab, &velotab, NULL, NULL, &edgetab, &edlotab);
  for (vertnum = 0, cutval = dltval = 0; vertnum < vertnbr; vertnum ++) {
    SCOTCH_Num          edgenum;

    if ((parttab[vertnum] < 0) || (parttab[vertnum] > 1)) {
      SCOTCH_errorPrint ("testPart: invalid part array");
      exit (EXIT_FAILURE);
    }
    dltval += ((velotab != NULL) ? velotab[vertnum] : 1) * (1 - 2 * parttab[vertnum]);
    for (edgenum = verttab[vertnum]; edgenum < vendtab[vertnum]; edgenum ++) {
      if (parttab[edgetab[edgenum - baseval] - baseval] != parttab[vertnum])
        cutval += (edlotab != NULL) ? edlotab[edgenum - baseval] : 1;
    }
  }

  *cutptr = cutval / 2;                           /* Every cut edge was seen from its two ends */
  *dltptr = (dltval < 0) ? (- dltval) : dltval;
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Context      contdat;
  SCOTCH_Graph        orggrafdat;                 /* Graph as loaded          */
  SCOTCH_Graph        grafdat;                    /* Graph bound to a context */
  SCOTCH_Num          vertnbr;
  SCOTCH_Num *        parttab;
  SCOTCH_Num          cutval;
  SCOTCH_Num          dltval;
  SCOTCH_Num          cutbst;                     /* Best of the tries taken one at a time */
  SCOTCH_Num          dltbst;
  int                 trybst;
  int                 trynbr;
  int                 trynum;
  FILE *              fileptr;

  SCOTCH_errorProg (argv[0]);

  if (argc != 4) {
    SCOTCH_errorPrint ("usage: %s graph_file try_nbr seed", argv[0]);
    exit (EXIT_FAILURE);
  }
  trynbr = atoi (argv[2]);
  if (trynbr < 1) {
    SCOTCH_errorPrint ("main: invalid parameters");
    exit (EXIT_FAILURE);
  }

  if (SCOTCH_graphInit (&orggrafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphLoad (&orggrafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);
  SCOTCH_graphSize (&orggrafdat, &vertnbr, NULL);

  if ((SCOTCH_contextInit        (&contdat)          != 0) || /* One thread performs all the tries */
      (SCOTCH_contextThreadSpawn (&contdat, 1, NULL) != 0)) {
    SCOTCH_errorPrint ("main: cannot initialize context");
    exit (EXIT_FAILURE);
  }
  SCOTCH_contextRandomSeed (&contdat, (SCOTCH_Num) atoi (argv[3]));
  if ((SCOTCH_graphInit        (&grafdat)                        != 0) ||
      (SCOTCH_contextBindGraph (&contdat, &orggrafdat, &grafdat) != 0)) {
    SCOTCH_errorPrint ("main: cannot bind graph to context");
    exit (EXIT_FAILURE);
  }

  if ((parttab = malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  SCOTCH_contextRandomReset (&contdat);           /* The tries, one at a time */
  cutbst =
  dltbst = 0;
  trybst = 0;
  for (trynum = 0; trynum < trynbr; trynum ++) {
    testPart (&grafdat, &orggrafdat, 1, parttab, &cutval, &dltval);
    if ((trynum == 0) || (cutval < cutbst) ||
        ((cutval == cutbst) && (dltval < dltbst))) {
      cutbst = cutval;
      dltbst = dltval;
      trybst = trynum;
    }
  }

  SCOTCH_contextRandomReset (&contdat);           /* The same tries, in one call */
  testPart (&grafdat, &orggrafdat, trynbr, parttab, &cutval, &dltval);

  if ((cutval != cutbst) || (dltval != dltbst)) {
    SCOTCH_errorPrint ("main: %d tries gave a bipartition of cut %ld and load difference %ld, when try %d of them gives cut %ld and load difference %ld",
                       trynbr, (long) cutval, (long) dltval, trybst + 1, (long) cutbst, (long) dltbst);
    exit (EXIT_FAILURE);
  }

  free (parttab);
  SCOTCH_graphExit   (&grafdat);
  SCOTCH_graphExit   (&orggrafdat);
  SCOTCH_contextExit (&contdat);

  exit (EXIT_SUCCESS);
}
