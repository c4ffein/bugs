/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks the routines of the esMUMPS library that load and
**  save an ordering: orderLoad() and orderSave().
**
**  Usage: test_esmumps_order_io accept ordering_file
**         test_esmumps_order_io reject ordering_file
**         test_esmumps_order_io save-empty
**         test_esmumps_order_io save-fail ordering_file
**    accept     : the ordering of the file is valid: it is loaded, it
**                 passes orderCheck(), and what orderSave() writes of
**                 it loads back as the same ordering
**    reject     : the ordering of the file is not valid: orderLoad()
**                 must return an error
**    save-empty : an ordering without vertices is saved: its file must
**                 hold the three numbers of its header and its base
**                 value, and no rank
**    save-fail  : the ordering of the file is saved on a stream that
**                 fails to write one number, each number of the file in
**                 turn: orderSave() must return an error every time
*/

#define _GNU_SOURCE                               /* For fopencookie() */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

#include "../esmumps/module.h"
#include "../libscotch/common.h"
#include "scotch.h"
#include "../esmumps/order.h"

/*
**  A stream that fails to write one of the numbers it is given.
*/

typedef struct FailStream_ {
  long                      failnum;              /* Index of the write of a number that fails */
  long                      writnbr;              /* Number of writes of numbers seen so far   */
} FailStream;

static
ssize_t
failStreamWrite (
void *                      cookptr,
const char *                bufftab,
size_t                      buffsiz)
{
  FailStream *        failptr;
  size_t              buffnum;

  failptr = (FailStream *) cookptr;
  for (buffnum = 0; buffnum < buffsiz; buffnum ++) {
    if ((bufftab[buffnum] >= '0') && (bufftab[buffnum] <= '9'))
      break;
  }
  if ((buffnum < buffsiz) &&                      /* If a number is being written      */
      (failptr->writnbr ++ == failptr->failnum))  /* And it is the one that must fail  */
    return (0);

  return ((ssize_t) buffsiz);                     /* Else pretend everything is written */
}

/*
**  The helper routines.
*/

static
void
testOrderLoad (
Order * const               ordeptr,
const char * const          nameptr,
const int                   failval)              /* Whether loading is expected to fail */
{
  FILE *              fileptr;
  int                 o;

  if ((fileptr = fopen (nameptr, "r")) == NULL) {
    SCOTCH_errorPrint ("main: cannot open file");
    exit (EXIT_FAILURE);
  }
  orderInit (ordeptr);
  o = orderLoad (ordeptr, fileptr);
  fclose (fileptr);

  if ((o == 0) && (failval != 0)) {
    SCOTCH_errorPrint ("main: invalid ordering accepted (orderCheck returns %d)", orderCheck (ordeptr));
    exit (EXIT_FAILURE);
  }
  if ((o != 0) && (failval == 0)) {
    SCOTCH_errorPrint ("main: cannot load ordering");
    exit (EXIT_FAILURE);
  }
}

static
void
testAccept (
const char * const          nameptr)
{
  Order               ordedat;
  Order               ordetmp;
  FILE *              fileptr;
  INT                 vertnbr;

  testOrderLoad (&ordedat, nameptr, 0);
  if (orderCheck (&ordedat) != 0) {
    SCOTCH_errorPrint ("main: invalid ordering loaded");
    exit (EXIT_FAILURE);
  }

  if ((fileptr = tmpfile ()) == NULL) {
    SCOTCH_errorPrint ("main: cannot open temporary file");
    exit (EXIT_FAILURE);
  }
  if (orderSave (&ordedat, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot save ordering");
    exit (EXIT_FAILURE);
  }
  rewind (fileptr);
  orderInit (&ordetmp);
  if (orderLoad (&ordetmp, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot load saved ordering");
    exit (EXIT_FAILURE);
  }
  fclose (fileptr);

  vertnbr = ordedat.rangtab[ordedat.cblknbr] - ordedat.rangtab[0];
  if ((ordetmp.cblknbr != ordedat.cblknbr) ||
      (memcmp (ordetmp.rangtab, ordedat.rangtab, (ordedat.cblknbr + 1) * sizeof (INT)) != 0) ||
      (memcmp (ordetmp.permtab, ordedat.permtab, vertnbr * sizeof (INT)) != 0) ||
      (memcmp (ordetmp.peritab, ordedat.peritab, vertnbr * sizeof (INT)) != 0)) {
    SCOTCH_errorPrint ("main: saved ordering differs from original ordering");
    exit (EXIT_FAILURE);
  }

  orderExit (&ordetmp);
  orderExit (&ordedat);
}

static
void
testReject (
const char * const          nameptr)
{
  Order               ordedat;

  testOrderLoad (&ordedat, nameptr, 1);
  orderExit (&ordedat);                           /* A failed load leaves an ordering that can be freed */
}

static
void
testSaveEmpty (void)
{
  Order               ordedat;
  FILE *              fileptr;
  long                datatab[5];
  int                 datanbr;

  orderInit (&ordedat);                           /* No column block, no vertex, base value is 0 */
  if (((ordedat.rangtab = (INT *) malloc (1 * sizeof (INT))) == NULL) ||
      ((ordedat.permtab = (INT *) malloc (0 * sizeof (INT))) == NULL) ||
      ((ordedat.peritab = (INT *) malloc (0 * sizeof (INT))) == NULL)) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  ordedat.cblknbr    = 0;
  ordedat.rangtab[0] = 0;

  if ((fileptr = tmpfile ()) == NULL) {
    SCOTCH_errorPrint ("main: cannot open temporary file");
    exit (EXIT_FAILURE);
  }
  if (orderSave (&ordedat, fileptr) != 0) {
    SCOTCH_errorPrint ("main: cannot save ordering");
    exit (EXIT_FAILURE);
  }
  rewind (fileptr);
  for (datanbr = 0; datanbr < 5; datanbr ++) {    /* Read one more number than expected */
    if (fscanf (fileptr, "%ld", &datatab[datanbr]) != 1)
      break;
  }
  fclose (fileptr);

  if ((datanbr != 4) ||                           /* Version, cblknbr, vertnbr, rangtab[0] */
      (datatab[0] != 0) || (datatab[1] != 0) || (datatab[2] != 0) || (datatab[3] != 0)) {
    SCOTCH_errorPrint ("main: invalid file for an ordering without vertices (%d numbers, should be 4)", datanbr);
    exit (EXIT_FAILURE);
  }

  free (ordedat.peritab);
  free (ordedat.permtab);
  free (ordedat.rangtab);
}

static
void
testSaveFail (
const char * const          nameptr)
{
  Order                     ordedat;
  FailStream                faildat;
  FILE *                    fileptr;
  cookie_io_functions_t     functab = { NULL, failStreamWrite, NULL, NULL };
  long                      failnum;
  int                       o;

  testOrderLoad (&ordedat, nameptr, 0);

  for (failnum = 0; ; failnum ++) {               /* For each number of the file, in turn */
    faildat.failnum = failnum;
    faildat.writnbr = 0;
    if ((fileptr = fopencookie (&faildat, "w", functab)) == NULL) {
      SCOTCH_errorPrint ("main: cannot open failing stream");
      exit (EXIT_FAILURE);
    }
    setvbuf (fileptr, NULL, _IONBF, 0);           /* Every number is written as soon as it is printed */
    o = orderSave (&ordedat, fileptr);
    fclose (fileptr);

    if (faildat.writnbr <= failnum) {             /* No number left to fail */
      if (o != 0) {
        SCOTCH_errorPrint ("main: cannot save ordering");
        exit (EXIT_FAILURE);
      }
      break;
    }
    if (o == 0) {
      SCOTCH_errorPrint ("main: failure to write number %ld of the file not reported", failnum);
      exit (EXIT_FAILURE);
    }
  }
  if (failnum < 3) {                              /* The header, one range value and one rank, at least */
    SCOTCH_errorPrint ("main: only %ld writes were made to fail", failnum);
    exit (EXIT_FAILURE);
  }

  orderExit (&ordedat);
}

/*
**  The main routine.
*/

int
main (
int                 argc,
char *              argv[])
{
  SCOTCH_errorProg (argv[0]);

  if ((argc == 3) && (strcmp (argv[1], "accept") == 0))
    testAccept (argv[2]);
  else if ((argc == 3) && (strcmp (argv[1], "reject") == 0))
    testReject (argv[2]);
  else if ((argc == 2) && (strcmp (argv[1], "save-empty") == 0))
    testSaveEmpty ();
  else if ((argc == 3) && (strcmp (argv[1], "save-fail") == 0))
    testSaveFail (argv[2]);
  else {
    SCOTCH_errorPrint ("usage: %s accept|reject|save-fail ordering_file, or %s save-empty", argv[0], argv[0]);
    exit (EXIT_FAILURE);
  }

  exit (EXIT_SUCCESS);
}
