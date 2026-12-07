/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test builds by hand the symbolic block matrix of a large
**  factorization (a few column blocks only, but hundreds of millions of
**  unknowns in each of them, so that nothing big is allocated) and checks
**  the number of non-zeros and the operation count that symbolCost()
**  returns against the same sums computed in double precision.
**
**  Every node number and every number of unknowns of these matrices fits
**  in an INT.  The costs do not, which is why they are of type double.
*/

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../esmumps/module.h"
#include "../libscotch/common.h"
#include "scotch.h"
#include "../esmumps/dof.h"
#include "../esmumps/symbol.h"

#define COSTEPSILON                 1e-12         /* Relative error allowed on a cost: rounding only */

#define CBLKMAX                     4
#define BLOKMAX                     7

/*
**  The matrices.  All are of base 0, with one unknown per node.
*/

typedef struct TestMatrix_ {
  const char *              nameptr;              /* Name of the case                            */
  INT                       cblknbr;              /* Number of column blocks                     */
  INT                       bloknbr;              /* Number of blocks                            */
  INT                       nodenbr;              /* Number of nodes                             */
  SymbolCblk                cblktab[CBLKMAX + 1]; /* Column blocks: first and last column, block */
  SymbolBlok                bloktab[BLOKMAX];     /* Blocks: first and last row, facing column   */
} TestMatrix;

static TestMatrix           matrtab[] = {
  { "one-row-block",                              /* 1e8 columns, facing one block of 4e8 rows */
    2, 3, 500000000,
    { {         0,   99999999, 0 },
      { 100000000,  499999999, 2 },
      { 500000000,  500000000, 3 } },
    { {         0,   99999999, 0 },
      { 100000000,  499999999, 1 },
      { 100000000,  499999999, 1 } } },
  { "one-tall-row-block",                         /* 5e8 columns, facing one block of 1.1e9 rows */
    2, 3, 1600000000,
    { {          0,  499999999, 0 },
      {  500000000, 1599999999, 2 },
      { 1600000000, 1600000000, 3 } },
    { {          0,  499999999, 0 },
      {  500000000, 1599999999, 1 },
      {  500000000, 1599999999, 1 } } },
  { "three-row-blocks",                           /* 1e8 columns, facing blocks of 1e8, 6e8 and 6e8 rows */
    4, 7, 1400000000,
    { {          0,   99999999, 0 },
      {  100000000,  199999999, 4 },
      {  200000000,  799999999, 5 },
      {  800000000, 1399999999, 6 },
      { 1400000000, 1400000000, 7 } },
    { {          0,   99999999, 0 },
      {  100000000,  199999999, 1 },
      {  200000000,  799999999, 2 },
      {  800000000, 1399999999, 3 },
      {  100000000,  199999999, 1 },
      {  200000000,  799999999, 2 },
      {  800000000, 1399999999, 3 } } } };

/* This routine computes in double precision the
** costs of the LDL^t factorization of the given
** matrix, column block by column block: for each
** of them, of width l, the l*(l+g) coefficients
** it stores, g being the number of its
** extra-diagonal rows, and the operations of its
** elimination, as symbol_cost.c details them.
*/

static
void
testCost (
const TestMatrix * const    matrptr,
double * const              nnzptr,
double * const              opcptr)
{
  INT                 cblknum;
  double              nnzval;
  double              opcval;

  nnzval =
  opcval = 0.0;
  for (cblknum = 0; cblknum < matrptr->cblknbr; cblknum ++) {
    INT                 bloknum;
    double              cdofnbr;                  /* Width of column block (l_k)                 */
    double              rdofnbr;                  /* Rows facing current column block (h_{ki})   */
    double              rdofsum;                  /* Rows below those (g_{ki}), then all of them */

    cdofnbr = (double) matrptr->cblktab[cblknum].lcolnum - (double) matrptr->cblktab[cblknum].fcolnum + 1.0;
    rdofsum = 0.0;
    for (bloknum = matrptr->cblktab[cblknum + 1].bloknum - 1; /* Every extra-diagonal block faces another column block */
         bloknum > matrptr->cblktab[cblknum].bloknum; bloknum --) {
      rdofnbr = (double) matrptr->bloktab[bloknum].lrownum - (double) matrptr->bloktab[bloknum].frownum + 1.0;

      opcval  += rdofnbr * (rdofnbr + 1.0 + 2.0 * rdofsum) * 0.5 +
                 (rdofnbr + rdofsum) * cdofnbr * (2.0 * rdofnbr + 1.0);
      rdofsum += rdofnbr;
    }

    nnzval += (cdofnbr + rdofsum) * cdofnbr;
    opcval += cdofnbr * (cdofnbr * (2.0 * cdofnbr + 6.0 * rdofsum + 3.0) + 1.0) / 6.0;
  }

  *nnzptr = nnzval;
  *opcptr = opcval;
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
  SymbolMatrix        symbdat;
  Dof                 deofdat;
  TestMatrix *        matrptr;
  double              nnzval;
  double              nnzref;
  double              opcval;
  double              opcref;
  int                 matrnum;

  SCOTCH_errorProg (argv[0]);

  matrptr = NULL;
  if (argc == 2) {
    for (matrnum = 0; matrnum < (int) (sizeof (matrtab) / sizeof (TestMatrix)); matrnum ++) {
      if (strcmp (argv[1], matrtab[matrnum].nameptr) == 0)
        matrptr = &matrtab[matrnum];
    }
  }
  if (matrptr == NULL) {
    SCOTCH_errorPrint ("usage: %s one-row-block|one-tall-row-block|three-row-blocks", argv[0]);
    exit (EXIT_FAILURE);
  }

  symbolInit (&symbdat);
  symbdat.baseval = 0;
  symbdat.cblknbr = matrptr->cblknbr;
  symbdat.bloknbr = matrptr->bloknbr;
  symbdat.cblktab = matrptr->cblktab;
  symbdat.bloktab = matrptr->bloktab;
  symbdat.nodenbr = matrptr->nodenbr;
  if (symbolCheck (&symbdat) != 0) {
    SCOTCH_errorPrint ("main: invalid symbolic matrix");
    exit (EXIT_FAILURE);
  }

  dofInit     (&deofdat);
  dofConstant (&deofdat, 0, symbdat.nodenbr, 1);  /* One unknown per node */

  if (symbolCost (&symbdat, &deofdat, SYMBOLCOSTLDLT, &nnzval, &opcval) != 0) {
    SCOTCH_errorPrint ("main: cannot compute costs");
    exit (EXIT_FAILURE);
  }
  dofExit (&deofdat);

  testCost (matrptr, &nnzref, &opcref);
  printf ("NNZ: %.15le\nOPC: %.15le\n", nnzval, opcval);

  if (fabs (nnzval - nnzref) > (COSTEPSILON * nnzref)) {
    SCOTCH_errorPrint ("main: invalid number of non-zeros (%.15le, should be %.15le)", nnzval, nnzref);
    exit (EXIT_FAILURE);
  }
  if (fabs (opcval - opcref) > (COSTEPSILON * opcref)) {
    SCOTCH_errorPrint ("main: invalid operation count (%.15le, should be %.15le)", opcval, opcref);
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
