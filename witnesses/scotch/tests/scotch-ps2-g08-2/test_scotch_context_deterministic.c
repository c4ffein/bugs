/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks that, in a context that has the deterministic
**  option set, the ordering of a graph or of a mesh does not depend
**  on the number of threads of the context. The manual says of this
**  option that it "induces a deterministic behavior across multiple
**  runs, for any number of threads".
**
**  The graph or mesh is ordered with the default strategy, first in a
**  context of one thread, then in a context of thrdnbr threads. The
**  pseudo-random generator is reset before each computation. The two
**  orderings must be identical.
**
**  Usage: test_scotch_context_deterministic graph|mesh file thrdnbr
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

/* This routine orders the given graph or mesh in a
** deterministic context of the given number of threads.
*/

static
void
testOrder (
SCOTCH_Graph * const        grafptr,              /* Graph to order, or NULL       */
SCOTCH_Mesh * const         meshptr,              /* Mesh to order, or NULL        */
const int                   thrdnbr,
SCOTCH_Num * const          permtab,              /* Permutation array             */
SCOTCH_Num * const          cblkptr)              /* Pointer to number of blocks   */
{
  SCOTCH_Context      contdat;
  SCOTCH_Graph        cgrfdat;                    /* Context graph */
  SCOTCH_Mesh         cmshdat;                    /* Context mesh  */
  SCOTCH_Strat        stradat;
  int                 o;

  SCOTCH_randomReset ();                          /* Same pseudo-random sequence for every computation */

  if (SCOTCH_contextInit (&contdat) != 0) {
    SCOTCH_errorPrint ("testOrder: cannot initialize context");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_contextOptionSetNum (&contdat, SCOTCH_OPTIONNUMDETERMINISTIC, 1) != 0) {
    SCOTCH_errorPrint ("testOrder: cannot set deterministic option");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_contextThreadSpawn (&contdat, thrdnbr, NULL) != 0) {
    SCOTCH_errorPrint ("testOrder: cannot spawn threads");
    exit (EXIT_FAILURE);
  }

  SCOTCH_stratInit (&stradat);                    /* Default strategy */
  if (grafptr != NULL) {
    SCOTCH_graphInit (&cgrfdat);
    if (SCOTCH_contextBindGraph (&contdat, grafptr, &cgrfdat) != 0) {
      SCOTCH_errorPrint ("testOrder: cannot bind context (1)");
      exit (EXIT_FAILURE);
    }
    o = SCOTCH_graphOrder (&cgrfdat, &stradat, permtab, NULL, cblkptr, NULL, NULL);
    SCOTCH_graphExit (&cgrfdat);                  /* Free the context graph before its bound context */
  }
  else {
    SCOTCH_meshInit (&cmshdat);
    if (SCOTCH_contextBindMesh (&contdat, meshptr, &cmshdat) != 0) {
      SCOTCH_errorPrint ("testOrder: cannot bind context (2)");
      exit (EXIT_FAILURE);
    }
    o = SCOTCH_meshOrder (&cmshdat, &stradat, permtab, NULL, cblkptr, NULL, NULL);
    SCOTCH_meshExit (&cmshdat);
  }
  if (o != 0) {
    SCOTCH_errorPrint ("testOrder: cannot compute ordering");
    exit (EXIT_FAILURE);
  }

  SCOTCH_stratExit   (&stradat);
  SCOTCH_contextExit (&contdat);
}

int
main (
int                 argc,
char *              argv[])
{
  FILE *              fileptr;
  SCOTCH_Graph        grafdat;
  SCOTCH_Mesh         meshdat;
  SCOTCH_Num          vertnbr;                    /* Number of vertices or of nodes to order */
  SCOTCH_Num          vertnum;
  SCOTCH_Num          diffnbr;
  SCOTCH_Num *        permtab[2];                 /* Orderings with one thread and with several */
  SCOTCH_Num          cblktab[2];
  int                 grafval;
  int                 thrdnbr;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 4) ||
      ((strcmp (argv[1], "graph") != 0) && (strcmp (argv[1], "mesh") != 0)) ||
      ((thrdnbr = atoi (argv[3])) < 2)) {
    SCOTCH_errorPrint ("usage: %s graph|mesh file thrdnbr", argv[0]);
    exit (EXIT_FAILURE);
  }
  grafval = (strcmp (argv[1], "graph") == 0);

  SCOTCH_randomSeed (1);                          /* Do not depend on the time of the launch */

  if ((fileptr = fopen (argv[2], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (grafval != 0) {
    SCOTCH_graphInit (&grafdat);
    if (SCOTCH_graphLoad (&grafdat, fileptr, -1, 0) != 0) {
      SCOTCH_errorPrint ("main: cannot load graph");
      exit (EXIT_FAILURE);
    }
    SCOTCH_graphSize (&grafdat, &vertnbr, NULL);
  }
  else {
    SCOTCH_meshInit (&meshdat);
    if (SCOTCH_meshLoad (&meshdat, fileptr, -1) != 0) {
      SCOTCH_errorPrint ("main: cannot load mesh");
      exit (EXIT_FAILURE);
    }
    SCOTCH_meshSize (&meshdat, NULL, &vertnbr, NULL);
  }
  fclose (fileptr);

  if (((permtab[0] = (SCOTCH_Num *) malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL) ||
      ((permtab[1] = (SCOTCH_Num *) malloc (vertnbr * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  testOrder ((grafval != 0) ? &grafdat : NULL, (grafval != 0) ? NULL : &meshdat, 1,       permtab[0], &cblktab[0]);
  testOrder ((grafval != 0) ? &grafdat : NULL, (grafval != 0) ? NULL : &meshdat, thrdnbr, permtab[1], &cblktab[1]);

  for (vertnum = 0, diffnbr = 0; vertnum < vertnbr; vertnum ++) {
    if (permtab[0][vertnum] != permtab[1][vertnum])
      diffnbr ++;
  }
  if ((diffnbr != 0) || (cblktab[0] != cblktab[1])) {
    SCOTCH_errorPrint ("main: with the deterministic option set, the ordering computed with %d threads differs from the one computed with 1 thread for " SCOTCH_NUMSTRING " vertices out of " SCOTCH_NUMSTRING,
                       thrdnbr, diffnbr, vertnbr);
    exit (EXIT_FAILURE);
  }

  free (permtab[0]);
  free (permtab[1]);
  if (grafval != 0)
    SCOTCH_graphExit (&grafdat);
  else
    SCOTCH_meshExit (&meshdat);

  exit (EXIT_SUCCESS);
}
