/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  Wrappers for test_scotch_graph_order, linked with "--wrap" (see
**  ../_common/check_test_program_fault.sh): an ordering the direct
**  permutation of which is wrong when the test program looks at it.
**  The fault is put in the permutation array of the user once
**  SCOTCH_graphOrderCheck() has passed, so that it is for the check of
**  the test program itself, checkOrder(), to see it, whatever the
**  library routine checks.
**
**  A program which then initializes its next ordering has not seen it.
**
**  FAULT=pair  : two vertices get the same rank, which is a valid one
**  FAULT=value : one vertex gets a rank below the base value
**  FAULT=none  : nothing is changed
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scotch.h"

int                         __real_SCOTCH_graphOrderInit (const SCOTCH_Graph * const, SCOTCH_Ordering * const, SCOTCH_Num * const, SCOTCH_Num * const, SCOTCH_Num * const, SCOTCH_Num * const, SCOTCH_Num * const);
int                         __real_SCOTCH_graphOrderCheck (const SCOTCH_Graph * const, const SCOTCH_Ordering * const);

static SCOTCH_Num *         faultpermtab = NULL;  /* Direct permutation array of the ordering */
static int                  faultflag = 0;        /* Set once the fault is in                 */

int
__wrap_SCOTCH_graphOrderInit (
const SCOTCH_Graph * const  grafptr,
SCOTCH_Ordering * const     ordeptr,
SCOTCH_Num * const          permtab,
SCOTCH_Num * const          peritab,
SCOTCH_Num * const          cblkptr,
SCOTCH_Num * const          rangtab,
SCOTCH_Num * const          treetab)
{
  if (faultflag == 1) {                           /* The program is past its check of the ordering */
    fprintf (stderr, "PASSED: SCOTCH_graphOrderInit() is called again\n");
    faultflag = 2;
  }
  faultpermtab = permtab;

  return (__real_SCOTCH_graphOrderInit (grafptr, ordeptr, permtab, peritab, cblkptr, rangtab, treetab));
}

int
__wrap_SCOTCH_graphOrderCheck (
const SCOTCH_Graph * const    grafptr,
const SCOTCH_Ordering * const ordeptr)
{
  const char *        faultstr;
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertnbr;
  int                 o;

  o = __real_SCOTCH_graphOrderCheck (grafptr, ordeptr);

  faultstr = getenv ("FAULT");
  SCOTCH_graphData (grafptr, &baseval, &vertnbr, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
  if ((o != 0) || (faultstr == NULL) || (faultflag != 0) || (faultpermtab == NULL) || (vertnbr < 7))
    return (o);

  if (strcmp (faultstr, "pair") == 0) {
    faultpermtab[5] = faultpermtab[6];
    fprintf (stderr, "FAULT: two vertices have the same rank in the direct permutation\n");
    faultflag = 1;
  }
  else if (strcmp (faultstr, "value") == 0) {
    faultpermtab[5] = baseval - 7;
    fprintf (stderr, "FAULT: a rank of the direct permutation is below the base value\n");
    faultflag = 1;
  }

  return (o);
}
