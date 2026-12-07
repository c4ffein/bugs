/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 c4ffein */

/*
**  This test checks that SCOTCH_dgraphStat() computes its statistics
**  from data that it has set.  It calls the routine from a thread the
**  stack of which has been filled with a byte pattern, so that any
**  local variable which the routine does not set holds a large
**  number: summing such numbers across the processes overflows, which
**  the undefined behavior sanitizer reports.  The statistics returned
**  are also compared with what is known of the graph, which has
**  neither vertex loads nor edge loads.
*/

#include <mpi.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ptscotch.h"

#define STACKSIZ                    (8 * 1024 * 1024)
#define STACKPADSIZ                 (256 * 1024)

/*+ The statistics of a distributed graph. +*/

typedef struct TestStat_ {
  SCOTCH_Dgraph *           grafptr;
  int                       o;                    /*+ Return value of SCOTCH_dgraphStat() +*/
  SCOTCH_Num                velomin;
  SCOTCH_Num                velomax;
  SCOTCH_Num                velosum;
  double                    veloavg;
  double                    velodlt;
  SCOTCH_Num                degrmin;
  SCOTCH_Num                degrmax;
  double                    degravg;
  double                    degrdlt;
  SCOTCH_Num                edlomin;
  SCOTCH_Num                edlomax;
  SCOTCH_Num                edlosum;
  double                    edloavg;
  double                    edlodlt;
} TestStat;

/* The address sanitizer, when it is there, must
** leave local variables on the stack of the thread:
** by default it moves them to a stack of its own.
*/

const char *
__asan_default_options (void)
{
  return ("detect_stack_use_after_return=0");
}

/* This routine is the body of the thread
** that computes the statistics. Its unused
** array keeps the routines that it calls away
** from the top of the stack, which the start
** of the thread has written to.
** It returns:
** - NULL  : in all cases.
*/

static
void *
testStat (
void *              dataptr)
{
  volatile char       dummtab[STACKPADSIZ];

  TestStat * const    statptr = (TestStat *) dataptr;

  dummtab[0] = 0;

  statptr->o = SCOTCH_dgraphStat (statptr->grafptr, &statptr->velomin, &statptr->velomax, &statptr->velosum, &statptr->veloavg, &statptr->velodlt,
                                  &statptr->degrmin, &statptr->degrmax, &statptr->degravg, &statptr->degrdlt,
                                  &statptr->edlomin, &statptr->edlomax, &statptr->edlosum, &statptr->edloavg, &statptr->edlodlt);

  return (NULL);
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
  SCOTCH_Dgraph       grafdat;
  SCOTCH_Num          vertglbnbr;
  SCOTCH_Num          edgeglbnbr;
  TestStat            statdat;
  pthread_attr_t      attrdat;
  pthread_t           thrdval;
  void *              stacptr;                    /* Stack of the thread */
  FILE *              fileptr;
  int                 thrdprolvl;

  SCOTCH_errorProg (argv[0]);

  if (MPI_Init_thread (&argc, &argv, MPI_THREAD_MULTIPLE, &thrdprolvl) != MPI_SUCCESS) {
    SCOTCH_errorPrint ("main: cannot initialize");
    exit (EXIT_FAILURE);
  }

  if (argc != 2) {
    SCOTCH_errorPrint ("usage: %s graph_file", argv[0]);
    exit (EXIT_FAILURE);
  }

  proccomm = MPI_COMM_WORLD;
  MPI_Comm_rank (proccomm, &proclocnum);

  if (SCOTCH_dgraphInit (&grafdat, proccomm) != 0) {
    SCOTCH_errorPrint ("main: cannot initialize graph");
    exit (EXIT_FAILURE);
  }
  fileptr = NULL;
  if ((proclocnum == 0) &&
      ((fileptr = fopen (argv[1], "r")) == NULL)) {
    SCOTCH_errorPrint ("main: cannot open graph file");
    exit (EXIT_FAILURE);
  }
  if (SCOTCH_dgraphLoad (&grafdat, fileptr, -1, 0) != 0) {
    SCOTCH_errorPrint ("main: cannot load graph");
    exit (EXIT_FAILURE);
  }
  if (fileptr != NULL)
    fclose (fileptr);

  SCOTCH_dgraphSize (&grafdat, &vertglbnbr, NULL, &edgeglbnbr, NULL);

  if (posix_memalign (&stacptr, 4096, STACKSIZ) != 0) {
    SCOTCH_errorPrint ("main: out of memory");
    exit (EXIT_FAILURE);
  }
  memset (stacptr, 0x7F, STACKSIZ);               /* What an unset variable will hold */

  statdat.grafptr = &grafdat;
  if ((pthread_attr_init     (&attrdat)                    != 0) ||
      (pthread_attr_setstack (&attrdat, stacptr, STACKSIZ) != 0) ||
      (pthread_create        (&thrdval, &attrdat, testStat, (void *) &statdat) != 0) ||
      (pthread_join          (thrdval, NULL)               != 0)) {
    SCOTCH_errorPrint ("main: cannot run thread");
    exit (EXIT_FAILURE);
  }
  pthread_attr_destroy (&attrdat);
  free (stacptr);

  if (statdat.o != 0) {
    SCOTCH_errorPrint ("main: cannot compute statistics");
    exit (EXIT_FAILURE);
  }
  if ((statdat.velomin != 1) || (statdat.velomax != 1) || (statdat.velosum != vertglbnbr) ||
      (statdat.edlomin != 1) || (statdat.edlomax != 1) || (statdat.edlosum != (edgeglbnbr / 2)) ||
      (statdat.degrmin < 0)  || (statdat.degrmax < statdat.degrmin)) {
    SCOTCH_errorPrint ("main: invalid statistics");
    exit (EXIT_FAILURE);
  }

  SCOTCH_dgraphExit (&grafdat);

  MPI_Finalize ();
  exit (EXIT_SUCCESS);
}
