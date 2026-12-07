/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test makes one memory allocation of SCOTCH_dmeshDgraphDual()
**  fail on one process, and checks that the routine then returns an
**  error on every process, after which the dual graph can be built.
**
**  The allocation is named by the message that the routine prints
**  when it fails, not by its rank among the allocations of the call,
**  which changes with the mesh and from one version to the next.
**  Process 1 first finds this rank on a mesh of its own, where a
**  failure cannot leave another process waiting.
**
**  The mesh is made of elem_nbr elements per process, which all
**  share one node: every element is the neighbor of all the others.
**  With 5 elements per process the edge array of the dual graph has
**  to be extended; with 100, the edge hash table has to be resized
**  first.
**
**  Usage: test_scotch_dmesh_dgraph_dual_alloc elem_nbr message
*/

#include <mpi.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ptscotch.h"
#include "../_common/fishim.h"

#define FAILMAX                     64            /* More allocations than the routine performs before those of interest */

static const char *         errorprogptr = "";
static int                  errorprocnum = 0;
static int                  errorflagval = 1;     /* Messages are printed  */
static char                 errortab[256];        /* First message received since emptied */

/* The error handlers of the test, in place of those of
** the library (the three of them, so that nothing of
** libptscotcherr is needed). SCOTCH_errorPrint() keeps
** the first message, which tells the cause of what follows.
*/

void
SCOTCH_errorProg (
const char * const          progstr)
{
  errorprogptr = progstr;
}

void
SCOTCH_errorPrintW (
const char * const          errstr,
...)
{
  va_list             errlist;

  if (errorflagval != 0) {
    fprintf  (stderr, "%s(%d): WARNING: ", errorprogptr, errorprocnum);
    va_start (errlist, errstr);
    vfprintf (stderr, errstr, errlist);
    va_end   (errlist);
    fprintf  (stderr, "\n");
    fflush   (stderr);
  }
}

void
SCOTCH_errorPrint (
const char * const          errstr,
...)
{
  char                errotab[256];
  va_list             errlist;

  va_start  (errlist, errstr);
  vsnprintf (errotab, sizeof (errotab), errstr, errlist);
  va_end    (errlist);

  if (errortab[0] == '\0')
    strcpy (errortab, errotab);
  if (errorflagval != 0) {
    fprintf (stderr, "%s(%d): ERROR: %s\n", errorprogptr, errorprocnum, errotab);
    fflush  (stderr);
  }
}

/* This routine builds on the given communicator the mesh
** in which all elements share node 0.
*/

static
void
testMeshBuild (
SCOTCH_Dmesh * const        meshptr,
MPI_Comm                    proccomm,
const SCOTCH_Num            velmlocnbr,
SCOTCH_Num * const          velmloctab,
SCOTCH_Num * const          eelmloctab)
{
  if (SCOTCH_dmeshInit (meshptr, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize mesh");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dmeshBuildAdm (meshptr, 0, velmlocnbr, velmloctab, velmlocnbr, eelmloctab, 1) != 0) {
    SCOTCH_errorPrint ("main: cannot build mesh");
    exit (EXIT_FAILURE);
  }
}

int
main (
int                 argc,
char *              argv[])
{
  MPI_Comm            proccomm;
  int                 procglbnbr;
  int                 proclocnum;
  SCOTCH_Dmesh        meshdat;
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Num          velmlocnbr;
  SCOTCH_Num          velmlocnum;
  SCOTCH_Num *        velmloctab;
  SCOTCH_Num *        eelmloctab;
  int                 thrdprolvl;
  long                failnum;
  int                 reduloctab[2];
  int                 reduglbtab[2];
  int                 o;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }
  MPI_Comm_size (MPI_COMM_WORLD, &procglbnbr);
  MPI_Comm_rank (MPI_COMM_WORLD, &proclocnum);
  errorprocnum = proclocnum;

  if (argc != 3) {
    SCOTCH_errorPrint ("usage: %s elem_nbr message", argv[0]);
    exit (EXIT_FAILURE);
  }
  if (procglbnbr < 2) {
    SCOTCH_errorPrint ("main: at least two processes are needed");
    exit (EXIT_FAILURE);
  }
  if (fiLoaded () == 0) {
    SCOTCH_errorPrint ("main: allocation-failure shim not loaded");
    MPI_Finalize ();
    exit (77);
  }

  velmlocnbr = (SCOTCH_Num) atol (argv[1]);
  if ((velmlocnbr < 1) ||
      ((velmloctab = malloc ((velmlocnbr + 1) * sizeof (SCOTCH_Num))) == NULL) ||
      ((eelmloctab = malloc (velmlocnbr       * sizeof (SCOTCH_Num))) == NULL)) {
    SCOTCH_errorPrint ("main: invalid number of elements");
    exit (EXIT_FAILURE);
  }
  for (velmlocnum = 0; velmlocnum < velmlocnbr; velmlocnum ++) { /* Each element has one node: node 0 */
    velmloctab[velmlocnum] = velmlocnum;
    eelmloctab[velmlocnum] = 0;
  }
  velmloctab[velmlocnbr] = velmlocnbr;

  failnum = -1;
  if (proclocnum == 1) {                          /* Find the allocation to fail, on a mesh of process 1 alone */
    testMeshBuild (&meshdat, MPI_COMM_SELF, velmlocnbr, velmloctab, eelmloctab);

    errorflagval = 0;                             /* The failures of the search are not those of the test */
    for (failnum = 0; failnum < FAILMAX; failnum ++) {
      if (SCOTCH_dgraphInit (&grafdat, MPI_COMM_SELF) != 0)
        break;
      errortab[0] = '\0';
      fiArm (failnum);
      o = SCOTCH_dmeshDgraphDual (&meshdat, &grafdat, 1);
      if (fiDisarm () == 0) {                     /* No allocation left to fail */
        failnum = FAILMAX;
        break;
      }
      SCOTCH_dgraphExit (&grafdat);
      if (o == 0) {
        errorflagval = 1;
        SCOTCH_errorPrint ("main: failure of allocation %ld of SCOTCH_dmeshDgraphDual() not reported", failnum);
        exit (EXIT_FAILURE);
      }
      if (strstr (errortab, argv[2]) != NULL)     /* This is the one */
        break;
    }
    errorflagval = 1;
    if (failnum >= FAILMAX) {
      SCOTCH_errorPrint ("main: no allocation of SCOTCH_dmeshDgraphDual() fails with \"%s\"", argv[2]);
      exit (77);                                  /* Not in this version: cannot say */
    }
    SCOTCH_dmeshExit (&meshdat);
  }
  if (MPI_Bcast (&failnum, 1, MPI_LONG, 1, MPI_COMM_WORLD) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot communicate (1)");
    exit (EXIT_FAILURE);
  }

  if (MPI_Comm_dup (MPI_COMM_WORLD, &proccomm) != MPI_SUCCESS) { /* What the routine leaves on its communicator must not disturb the test */
    SCOTCH_errorPrint ("main: cannot duplicate communicator");
    exit (EXIT_FAILURE);
  }
  testMeshBuild (&meshdat, proccomm, velmlocnbr, velmloctab, eelmloctab);

  if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph (1)");
    exit (EXIT_FAILURE);
  }
  errortab[0] = '\0';
  if (proclocnum == 1)
    fiArm (failnum);
  o = SCOTCH_dmeshDgraphDual (&meshdat, &grafdat, 1);
  if (proclocnum == 1) {
    if ((fiDisarm () == 0) ||
        (strstr (errortab, argv[2]) == NULL)) {
      SCOTCH_errorPrint ("main: allocation %ld is not the one that fails with \"%s\" on %d processes", failnum, argv[2], procglbnbr);
      exit (77);
    }
  }

  reduloctab[0] = (o != 0) ? 1 : 0;               /* Processes on which the routine failed */
  if (MPI_Allreduce (reduloctab, reduglbtab, 1, MPI_INT, MPI_SUM, MPI_COMM_WORLD) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot communicate (2)");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[0] != procglbnbr) {
    if (proclocnum == 0)
      SCOTCH_errorPrint ("main: failure on process 1 reported on %d of %d processes", reduglbtab[0], procglbnbr);
    MPI_Finalize ();
    exit (EXIT_FAILURE);
  }
  SCOTCH_dgraphExit (&grafdat);

  if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) { /* Without failure, the dual graph is built */
    SCOTCH_errorPrint ("main: cannot initialize graph (2)");
    exit (EXIT_FAILURE);
  }
  o = SCOTCH_dmeshDgraphDual (&meshdat, &grafdat, 1);
  if (o == 0)
    o = SCOTCH_dgraphCheck (&grafdat);
  reduloctab[0] = (o != 0) ? 1 : 0;
  if (MPI_Allreduce (reduloctab, reduglbtab, 1, MPI_INT, MPI_SUM, MPI_COMM_WORLD) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot communicate (3)");
    exit (EXIT_FAILURE);
  }
  if (reduglbtab[0] != 0) {
    if (proclocnum == 0)
      SCOTCH_errorPrint ("main: cannot build dual graph after a failure");
    MPI_Finalize ();
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphExit (&grafdat);
  SCOTCH_dmeshExit  (&meshdat);
  free (eelmloctab);
  free (velmloctab);
  MPI_Comm_free (&proccomm);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
