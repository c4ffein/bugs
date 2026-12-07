/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test makes memory allocations of SCOTCH_graphCoarsen() or of
**  SCOTCH_graphCoarsenMatch() fail, one per call, and checks what the
**  routine returns.  The graph is bound to a context of the given
**  number of threads, so that the routine allocates nothing but its
**  own data.  Run with LeakSanitizer, the test also checks that a
**  failed call leaves nothing allocated.
**
**  Usage: test_graph_coarsen_alloc graph_file thread_number coarsen|match all|but-last|last
**    all      : every allocation of the call fails in turn
**    but-last : the same, save for the last allocation of the call
**    last     : only the last allocation of the call fails
**
**  The last allocation of SCOTCH_graphCoarsen() is the one that gives
**  back the unused end of the edge array of the coarse graph.  When
**  another one fails, the routine must return an error.  When this one
**  fails, the routine may also keep the array as it is: it must return
**  an error, or a coarse graph that is the one it returns when no
**  allocation fails.
*/

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"
#include "../_common/fishim.h"

#define COARVAL                     0.8           /* Maximum contraction ratio */

static SCOTCH_Graph         grafdat;              /* Graph bound to the context   */
static SCOTCH_Num           vertnbr;              /* Its number of vertices       */
static SCOTCH_Num *         multtab;              /* Multinode array              */
static SCOTCH_Num *         matetab;              /* Mating array                 */
static int                  matchval;             /* Whether to compute a matching only */

/* This routine runs the routine under test, the
** failnum-th allocation of which fails. It says
** in *failptr whether an allocation failed, and
** gives the size of the coarse graph.
** It returns what the routine returned. A failed
** allocation must make it return an error, unless
** tolrval is set, for the allocation that may
** fail without harm. When the routine returns 0,
** what it built is checked, and freed.
*/

static
int
testCoarsen (
const long                  failnum,
const int                   tolrval,              /* Whether routine may succeed if allocation fails */
int * const                 failptr,
long * const                allcptr,              /* Number of allocations of the call */
SCOTCH_Num * const          coarvertptr,
SCOTCH_Num * const          coaredgeptr)
{
  SCOTCH_Graph        coargrafdat;
  SCOTCH_Num          coarvertnbr;
  SCOTCH_Num          vertnum;
  int                 o;

  SCOTCH_randomReset ();                          /* Same matching at every call */
  *coarvertptr =
  *coaredgeptr = 0;

  if (matchval != 0) {
    coarvertnbr = 1;
    fiArm (failnum);
    o = SCOTCH_graphCoarsenMatch (&grafdat, &coarvertnbr, COARVAL, SCOTCH_COARSENNONE, matetab);
    *allcptr = fi_seen;
    *failptr = fiDisarm ();

    if ((o == 0) && (*failptr != 0) && (tolrval == 0)) {
      SCOTCH_errorPrint ("main: failure of allocation %ld not reported", failnum);
      exit (EXIT_FAILURE);
    }
    if (o == 0) {
      for (vertnum = 0; vertnum < vertnbr; vertnum ++) { /* Graph is of base 0 */
        if ((matetab[vertnum] < 0) || (matetab[vertnum] >= vertnbr) ||
            (matetab[matetab[vertnum]] != vertnum)) {
          SCOTCH_errorPrint ("main: invalid matching returned");
          exit (EXIT_FAILURE);
        }
      }
      *coarvertptr = coarvertnbr;
    }
    return (o);
  }

  if (SCOTCH_graphInit (&coargrafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph (2)");
    exit (EXIT_FAILURE);
  }
  fiArm (failnum);
  o = SCOTCH_graphCoarsen (&grafdat, 1, COARVAL, SCOTCH_COARSENNONE, &coargrafdat, multtab);
  *allcptr = fi_seen;
  *failptr = fiDisarm ();

  if ((o == 0) && (*failptr != 0) && (tolrval == 0)) {
    SCOTCH_errorPrint ("main: failure of allocation %ld not reported", failnum);
    exit (EXIT_FAILURE);
  }
  if (o == 0) {
    SCOTCH_Num *        coaredgetab;

    SCOTCH_graphData (&coargrafdat, NULL, coarvertptr, NULL, NULL, NULL, NULL, coaredgeptr, &coaredgetab, NULL);
    if ((*coaredgeptr > 0) && (coaredgetab == NULL)) { /* Graph is of base 0 */
      if (*failptr != 0)
        SCOTCH_errorPrint ("main: coarse graph of %ld arcs returned without edge array when allocation %ld fails",
                           (long) *coaredgeptr, failnum);
      else
        SCOTCH_errorPrint ("main: coarse graph of %ld arcs returned without edge array", (long) *coaredgeptr);
      exit (EXIT_FAILURE);
    }
    if (SCOTCH_graphCheck (&coargrafdat) != 0) {
      if (*failptr != 0)
        SCOTCH_errorPrint ("main: invalid coarse graph returned when allocation %ld fails", failnum);
      else
        SCOTCH_errorPrint ("main: invalid coarse graph returned");
      exit (EXIT_FAILURE);
    }
  }
  SCOTCH_graphExit (&coargrafdat);                /* The coarse graph can be freed, whether built or not */

  return (o);
}

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_Context      contdat;
  SCOTCH_Graph        orggrafdat;
  SCOTCH_Num          coarvertnbr;
  SCOTCH_Num          coaredgenbr;
  SCOTCH_Num          coarverttmp;
  SCOTCH_Num          coaredgetmp;
  FILE *              fileptr;
  long                allcnbr;                    /* Number of allocations of a call without failure */
  long                allctmp;
  long                failbas;
  long                failnnd;
  long                failnum;
  int                 failval;
  int                 thrdnbr;
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if ((argc != 5) ||
      ((thrdnbr = atoi (argv[2])) < 1) ||
      ((strcmp (argv[3], "coarsen") != 0) && (strcmp (argv[3], "match") != 0)) ||
      ((strcmp (argv[4], "all") != 0) && (strcmp (argv[4], "but-last") != 0) && (strcmp (argv[4], "last") != 0))) {
    SCOTCH_errorPrint ("usage: %s graph_file thread_number coarsen|match all|but-last|last", argv[0]);
    exit (EXIT_FAILURE);
  }
  matchval = (strcmp (argv[3], "match") == 0);

  if (fiLoaded () == 0) {
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    exit (77);
  }

  if (SCOTCH_graphInit (&orggrafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph (1)");
    exit (EXIT_FAILURE);
  }
  if ((fileptr = fopen (argv[1], "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_graphLoad (&orggrafdat, fileptr, 0, 0) != 0) { /* Graph is of base 0 */
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);
  SCOTCH_graphSize (&orggrafdat, &vertnbr, NULL);

  if (((multtab = malloc (vertnbr * 2 * sizeof (SCOTCH_Num))) == NULL) ||
      ((matetab = malloc (vertnbr     * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }

  if ((SCOTCH_contextInit        (&contdat)                != 0) || /* The threads exist before the first call */
      (SCOTCH_contextThreadSpawn (&contdat, thrdnbr, NULL) != 0) ||
      (SCOTCH_contextBindGraph   (&contdat, &orggrafdat, &grafdat) != 0)) {
    SCOTCH_errorPrint ("main: cannot create context");
    exit (EXIT_FAILURE);
  }

  o = testCoarsen (LONG_MAX, 0, &failval, &allcnbr, &coarvertnbr, &coaredgenbr); /* No allocation fails: count them */
  if ((o != 0) || (failval != 0)) {
    SCOTCH_errorPrint ("main: cannot coarsen graph");
    exit (EXIT_FAILURE);
  }
  if (allcnbr < 2) {                              /* The thread array and one queue, at least */
    SCOTCH_errorPrint ("main: only %ld allocations seen", allcnbr);
    exit (EXIT_FAILURE);
  }

  failbas = (strcmp (argv[4], "last")     == 0) ? (allcnbr - 1) : 0;
  failnnd = (strcmp (argv[4], "but-last") == 0) ? (allcnbr - 1) : allcnbr;
  for (failnum = failbas; failnum < failnnd; failnum ++) {
    o = testCoarsen (failnum, ((matchval == 0) && (failnum == (allcnbr - 1))), /* Only the shrinking of the edge array may fail */
                     &failval, &allctmp, &coarverttmp, &coaredgetmp);
    if (failval == 0) {                           /* Fewer allocations than in the first call */
      if (thrdnbr > 1)                            /* Threads may make it happen: nothing failed, then */
        continue;
      SCOTCH_errorPrint ("main: allocation %ld was not reached", failnum);
      exit (EXIT_FAILURE);
    }
    if ((o == 0) && (thrdnbr == 1) &&             /* With one thread, the same matching gives the same graph */
        ((coarverttmp != coarvertnbr) || (coaredgetmp != coaredgenbr))) {
      SCOTCH_errorPrint ("main: coarse graph differs when its edge array cannot be shrunk");
      exit (EXIT_FAILURE);
    }
  }

  SCOTCH_graphExit   (&grafdat);                  /* Free the context graph before its bound context */
  SCOTCH_contextExit (&contdat);
  SCOTCH_graphExit   (&orggrafdat);
  free (matetab);
  free (multtab);

  exit (EXIT_SUCCESS);
}
