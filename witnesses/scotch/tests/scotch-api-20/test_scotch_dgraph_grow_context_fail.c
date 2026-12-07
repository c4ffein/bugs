/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test calls SCOTCH_dgraphGrow() on a small distributed graph
**  while the preloaded allocation shim (fishim.c) makes an allocation
**  of the execution context of the routine fail (FI_FROM, FI_NTH).
**
**  SCOTCH_dgraphGrow() must return an error, and the last message
**  that it prints must bear its own name. To read the messages of
**  the library, the test provides the error handling routines
**  itself, in place of those of the libptscotcherr library, as the
**  user manual allows.
*/

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mpi.h>

#include "ptscotch.h"
#include "../_common/fishim.h"
#include "../_common/test_dgraph_chain.h"

#define VERTNBR                     8             /* Vertices per process */
#define DISTVAL                     2             /* Distance of growth   */

static char                 errorstrtab[1024] = ""; /* Last error message printed */

/*********************************/
/*                               */
/* The error handling routines.  */
/*                               */
/*********************************/

void
SCOTCH_errorProg (
const char * const          progstr)
{
}

void
SCOTCH_errorPrint (
const char * const          errstr,
...)
{
  va_list             errlist;

  va_start  (errlist, errstr);
  vsnprintf (errorstrtab, sizeof (errorstrtab), errstr, errlist);
  va_end    (errlist);

  fprintf (stderr, "ERROR: %s\n", errorstrtab);
  fflush  (stderr);
}

void
SCOTCH_errorPrintW (
const char * const          errstr,
...)
{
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
  MPI_Comm            proccomm;
  int                 proclocnum;
  int                 thrdprolvl;
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Num *        vertloctab;
  SCOTCH_Num *        edgeloctab;
  SCOTCH_Num *        seedloctab;
  SCOTCH_Num *        partgsttab;
  SCOTCH_Num          baseval;
  SCOTCH_Num          vertlocnbr;
  SCOTCH_Num          vertgstnbr;
  char                namestrtab[1024];
  int                 o;

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if (fiLoaded () == 0) {                         /* No allocation can fail without the shim */
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    MPI_Finalize ();
    exit (77);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_rank (proccomm, &proclocnum);

  if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  if (testDgraphChainBuild (&grafdat, proccomm, "ring", 0, VERTNBR, 0, &vertloctab, &edgeloctab) != 0) {
    SCOTCH_errorPrint ("main: cannot build graph");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphGhst (&grafdat) != 0) {
    SCOTCH_errorPrint ("main: cannot compute ghost edge array");
    exit (EXIT_FAILURE);
  }
  SCOTCH_dgraphData (&grafdat, &baseval, NULL, &vertlocnbr, NULL, &vertgstnbr, NULL, NULL, NULL,
                     NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);

  if (((seedloctab = malloc ((vertlocnbr + 1) * sizeof (SCOTCH_Num))) == NULL) || /* Seed array is re-used as queue array */
      ((partgsttab = malloc ((vertgstnbr + 1) * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: cannot allocate seed and part arrays");
    exit (EXIT_FAILURE);
  }
  memset (partgsttab, ~0, vertgstnbr * sizeof (SCOTCH_Num));
  seedloctab[0] = baseval;                        /* First local vertex is the seed of a color */
  partgsttab[0] = proclocnum;

  fiArm (-1);
  o = SCOTCH_dgraphGrow (&grafdat, 1, seedloctab, DISTVAL, partgsttab);
  if (fiDisarm () == 0) {                         /* Allocation to fail no longer exists: nothing was tested */
    SCOTCH_errorPrint ("main: no allocation failed");
    MPI_Finalize ();
    exit (77);
  }
  if (o == 0) {
    SCOTCH_errorPrint ("main: failure of allocation not reported");
    exit (EXIT_FAILURE);
  }
  if (strncmp (errorstrtab, "SCOTCH_dgraphGrow: ", 19) != 0) {
    strcpy (namestrtab, errorstrtab);
    SCOTCH_errorPrint ("main: SCOTCH_dgraphGrow reports its failure as \"%s\"", namestrtab);
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphExit (&grafdat);
  free (partgsttab);
  free (seedloctab);
  free (edgeloctab);
  free (vertloctab);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
